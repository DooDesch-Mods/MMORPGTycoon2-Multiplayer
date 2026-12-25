"""Chainable lab blocks for the two-instance Multiplayer lab.

Each block is one interaction. It checks a precondition, acts once and checks a
postcondition (a plugin log line, a Framework receipt or MCP state). A failed
check raises BlockError with the block name, the failed condition and the
evidence; the runner stops the chain there and never replays the action.

Blocks drive the game only through Framework requests, the Multiplayer MCP
mailbox and in-process synthetic input. They never use the OS cursor, window
focus or a real mouse.
"""
import json
import re
import shutil
import subprocess
import time
import uuid
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable

from local_acceptance import AcceptanceError, extract_result, read_json
from lobby_ui.framework_acceptance import OWNER, FrameworkUI

PLUGIN_LOG = Path('profile/data/doodesch.multiplayer/mt2mp.log')
PHASE = re.compile(r'\[OrderedStartup\] phase=(\w+)')
LOAD_IDENTITY = re.compile(r'\[LoadIdentity\] Normal load capture armed snapshot=([0-9a-f-]{36}) sha256=([0-9a-f]{64})')


class BlockError(RuntimeError):
    pass


@dataclass
class Block:
    name: str
    params: dict
    doc: str
    run: Callable


BLOCKS = {}


def block(name, doc, **params):
    """Register a block. params maps each parameter to its default; REQUIRED marks a mandatory one."""
    def register(function):
        BLOCKS[name] = Block(name, params, doc, function)
        return function
    return register


REQUIRED = object()


@dataclass
class Context:
    runner: object
    vars: dict = field(default_factory=dict)
    uis: dict = field(default_factory=dict)
    marks: dict = field(default_factory=dict)
    previous_marks: dict = field(default_factory=dict)
    chain_marks: dict = field(default_factory=dict)

    @property
    def peers(self):
        return list(self.runner.manifests)

    def ui(self, peer):
        if peer not in self.uis:
            self.uis[peer] = FrameworkUI(self.runner, peer)
        return self.uis[peer]

    def log_path(self, peer):
        return self.runner.root / peer / PLUGIN_LOG

    def log_size(self, peer):
        try:
            return self.log_path(peer).stat().st_size
        except FileNotFoundError:
            return 0

    def mark(self):
        if not self.chain_marks:
            self.chain_marks = {peer: self.log_size(peer) for peer in self.peers}
        self.previous_marks = self.marks or {peer: self.log_size(peer) for peer in self.peers}
        self.marks = {peer: self.log_size(peer) for peer in self.peers}

    def log_text(self, peer, since=None):
        """since: 'mark' = this step's start, 'previous' = the previous step's start, 'chain' = the chain's start,
        otherwise the whole log."""
        start = {'mark': self.marks, 'previous': self.previous_marks, 'chain': self.chain_marks}.get(since, {}).get(peer, 0)
        with self.log_path(peer).open('rb') as stream:
            stream.seek(start)
            return stream.read().decode('utf-8', errors='replace')

    def manifest(self, peer):
        return read_json(self.runner.manifests[peer])


def fail(name, condition, detail):
    raise BlockError(f'{name}: {condition} failed: {detail}')


def wait_log(ctx, name, peer, pattern, timeout, since='mark', forbid=None):
    """Wait for a regex in the peer's plugin log; a forbidden regex ends the wait early."""
    deadline = time.monotonic() + timeout
    regex, bad = re.compile(pattern), re.compile(forbid) if forbid else None
    while True:
        text = ctx.log_text(peer, since)
        match = regex.search(text)
        if match:
            return match
        if bad and bad.search(text):
            fail(name, 'postcondition', f'{peer} log has forbidden line {bad.search(text).group(0)!r} before {pattern!r}')
        if time.monotonic() >= deadline:
            tail = '\n'.join(text.strip().splitlines()[-4:])
            fail(name, 'postcondition', f'{peer} log has no {pattern!r} within {timeout}s; last lines:\n{tail}')
        time.sleep(0.5)


def last_phase(ctx, peer):
    phases = PHASE.findall(ctx.log_text(peer))
    return phases[-1] if phases else None


def framework(ctx, name, peer, target):
    try:
        return ctx.ui(peer).request('desktop_activate', {'target': target})
    except AcceptanceError as error:
        fail(name, 'action', f'{peer} Framework activation {target}: {error}')


def app_widget(ctx, name, peer, widget):
    receipt = framework(ctx, name, peer, f'app:{OWNER}:{widget}')
    # The app view confirms the native handler; the terminal panel queues the button for its next frame.
    terminal_queued = receipt.get('accepted') is True and receipt.get('queued') is True
    if receipt.get('handler_reached') is not True and not terminal_queued:
        fail(name, 'action', f'{peer} widget {widget} handler not reached: {receipt}')
    return receipt


HOLD_REJECTION = 'SNAPSHOT_HELD'
HOLD_WAIT_SECONDS = 300


def mcp(ctx, name, peer, tool, arguments=None):
    # The plugin refuses a request with SNAPSHOT_HELD before dispatch while an ordered save holds the world, so the
    # request had no effect and is sent again once the hold ends. A failed session keeps the same hold; the bounded
    # wait then ends the step with the last rejection.
    deadline = time.monotonic() + HOLD_WAIT_SECONDS
    while True:
        try:
            return ctx.runner.single(f'{name}-{peer}', peer, tool, arguments or {})
        except AcceptanceError as error:
            if HOLD_REJECTION not in str(error) or time.monotonic() >= deadline:
                fail(name, 'action', f'{peer} {tool}: {error}')
            print(f'  {name}: {peer} {tool} refused during an ordered hold; sending it again in 2 s', flush=True)
            time.sleep(2)


# Lobby and world selection

@block('open_app', 'Open the Multiplayer app through the Framework desktop (title icon or in-game Start menu).',
       peer=REQUIRED)
def open_app(ctx, name, peer):
    ui = ctx.ui(peer)
    mods = ui.request('status')['mods']
    rows = [index for index, mod in enumerate(mods) if mod.get('id') == OWNER and mod.get('active') is True]
    if len(rows) != 1:
        fail(name, 'precondition', f'{peer} active Multiplayer mod row is not unique: {[m.get("id") for m in mods]}')
    desktop = ui.request('desktop_status')
    if desktop.get('terminal') is True:
        # A failed or ended session keeps the Multiplayer terminal panel on screen; it is the open app.
        if desktop.get('owner') != OWNER or desktop.get('panel_visible') is not True:
            fail(name, 'precondition', f'{peer} terminal panel belongs to {desktop.get("owner")} or is hidden: {desktop}')
        return {'terminal': True, 'buttons': desktop.get('buttons')}
    if desktop.get('error'):
        fail(name, 'precondition', f'{peer} Framework desktop error {desktop["error"]}')
    if desktop.get('panel_open') is not True:
        if desktop.get('mode') == 3:
            framework(ctx, name, peer, 'start_menu')
            opened = framework(ctx, name, peer, 'start_mods')
        else:
            # Right after launch the title has no Mods window or visible icon yet; both appear once the desktop is up.
            deadline = time.monotonic() + 60
            while True:
                try:
                    opened = ui.request('desktop_activate', {'target': 'icon'})
                    break
                except AcceptanceError as error:
                    starting = any(text in str(error) for text in ('requires current game-thread Mods window', 'icon is not visible'))
                    if not starting or time.monotonic() >= deadline:
                        fail(name, 'action', f'{peer} Framework activation icon: {error}')
                    time.sleep(2)
        if opened.get('panel_open') is not True:
            fail(name, 'action', f'{peer} Mods panel did not open: {opened}')
        desktop = ui.request('desktop_status')
    target_page, slot = divmod(rows[0], 6)
    page = desktop.get('page')
    while page != target_page:
        framework(ctx, name, peer, 'next' if page < target_page else 'previous')
        page = ui.request('desktop_status').get('page')
    selected = framework(ctx, name, peer, f'mod{slot}')
    if selected.get('selected') != OWNER:
        fail(name, 'action', f'{peer} selected mod {selected.get("selected")} instead of {OWNER}')
    opened = framework(ctx, name, peer, 'open_app')
    if opened.get('handler_reached') is not True:
        fail(name, 'postcondition', f'{peer} open_app handler not reached: {opened}')
    return {'mode': desktop.get('mode'), 'open_app': opened}


def lobby_state(ctx, name, peer):
    """Native lobby read of a diagnostic build; None for a release build without the MCP mailbox."""
    if not (ctx.runner.root / peer / 'profile/diagnostics/multiplayer/status.json').is_file():
        return None
    return mcp(ctx, name, peer, 'game_read_native_lobby')


@block('press', 'Press one widget of the Multiplayer app. refused=true expects that the action is turned down with a notice.',
       peer=REQUIRED, widget=REQUIRED, refused=False)
def press(ctx, name, peer, widget, refused):
    receipt = app_widget(ctx, name, peer, widget)
    if refused:
        wait_log(ctx, name, peer, r'\[NativeLobby\] Notice: ', 15)
    return {'receipt': receipt}


@block('expect_screen', 'Wait until the Multiplayer screen of one peer shows a state (entry, connecting, lobby, loading, '
       'playing, leaving or failed), optionally with a number of members, of ready members or a chosen world.',
       peer=REQUIRED, screen=REQUIRED, members=None, ready=None, world=None, timeout=30)
def expect_screen(ctx, name, peer, screen, members, ready, world, timeout):
    deadline = time.monotonic() + timeout
    while True:
        view = (lobby_state(ctx, name, peer) or {}).get('lobby_screen') or {}
        listed = view.get('members') or []
        if view.get('screen') == screen and members in (None, len(listed)) and \
                ready in (None, sum(member['ready'] for member in listed)) and world in (None, bool(view.get('world'))):
            return {'screen': view}
        if time.monotonic() >= deadline:
            fail(name, 'postcondition', f'{peer} screen is not {screen} within {timeout}s; last: {view}')
        time.sleep(0.25)


@block('host_lobby', 'Press Host in the Multiplayer app; the host publishes its first roster. '
       'A host that is still admitted after an earlier Leave keeps hosting.', peer='host')
def host_lobby(ctx, name, peer):
    state = lobby_state(ctx, name, peer)
    if state and state.get('admitted') is True and state.get('local_role') == 'host':
        return {'already_hosting': True, 'saved_worlds': state.get('saved_worlds')}
    app_widget(ctx, name, peer, 'host')
    return {'roster': wait_log(ctx, name, peer, r'Host roster published generation=\d+ mask=1', 30).group(0)}


@block('join_lobby', 'Press Join on a client; the host roster then includes every joined peer.',
       peer='client-1', mask=3)
def join_lobby(ctx, name, peer, mask):
    state = lobby_state(ctx, name, peer)
    if state and state.get('admitted') is True and state.get('local_role') == 'client':
        return {'already_joined': True}
    app_widget(ctx, name, peer, 'join')
    wait_log(ctx, name, peer, r'Lobby action=MT2MPJoin', 30)
    return {'roster': wait_log(ctx, name, 'host', rf'Host roster published generation=\d+ mask={mask}\b', 45).group(0)}


@block('copy_save', 'Copy a saved world folder into the host profile of this run; the source stays untouched.',
       world=REQUIRED, source=REQUIRED, peer='host')
def copy_save(ctx, name, world, source, peer):
    origin = Path(source) / world
    if not origin.is_dir():
        fail(name, 'precondition', f'save folder missing: {origin}')
    saves = list((ctx.runner.root / peer / 'profile/game-data').glob('*/save'))
    if len(saves) != 1:
        fail(name, 'precondition', f'{peer} profile has {len(saves)} save folders; start the game to the title first')
    target = saves[0] / world
    if target.exists():
        # A save from an earlier session of this run is reused only while it still equals the source.
        differing = [item.name for item in origin.iterdir() if item.is_file() and
                     (not (target / item.name).is_file() or (target / item.name).stat().st_size != item.stat().st_size)]
        if differing:
            fail(name, 'precondition', f'{target} exists and differs from the source in {differing[:5]}; this block never overwrites a save')
        return {'target': str(target), 'reused': True}
    shutil.copytree(origin, target)
    files = sum(1 for _ in target.rglob('*') if _.is_file())
    if files == 0:
        fail(name, 'postcondition', f'{target} is empty after the copy')
    return {'target': str(target), 'files': files}


@block('refresh_worlds', 'Press the refresh button of the saved-world list.', peer='host')
def refresh_worlds(ctx, name, peer):
    app_widget(ctx, name, peer, 'list_refresh')
    return {'refresh': wait_log(ctx, name, peer, r'Lobby action=MT2MPRefresh', 15).group(0)}


@block('select_saved_world', 'Pick row N of the saved-world list and start it; both peers enter ordered startup.', peer='host', row=0)
def select_saved_world(ctx, name, peer, row):
    app_widget(ctx, name, peer, f'list{row}')
    wait_log(ctx, name, peer, r'World chosen path=', 15)
    app_widget(ctx, name, peer, 'start')
    return {peer_name: wait_log(ctx, name, peer_name, r'\[OrderedStartup\] phase=selected', 30).group(0)
            for peer_name in ctx.peers}


@block('load_after_join', 'After a join in processes that already played together: a host that kept its shared '
       'world reloads it for the joined peer by itself; otherwise pick row N of the saved-world list.',
       peer='host', row=0, grace=15)
def load_after_join(ctx, name, peer, row, grace):
    selected = r'\[OrderedStartup\] phase=selected'
    deadline = time.monotonic() + grace
    while time.monotonic() < deadline:
        if re.search(selected, ctx.log_text(peer, 'chain')):
            return {'reload': 'started by the join'}
        time.sleep(0.5)
    open_app(ctx, name, peer)
    refresh_worlds(ctx, name, peer)
    return {'reload': 'picked from the list', 'selected': select_saved_world(ctx, name, peer, row)}


@block('wait_for_phase', 'Wait until ordered startup reaches a phase on one peer or on all peers.',
       phase=REQUIRED, peer='all', timeout=180, since='previous', forbid=r'\[OrderedStartup\] phase=failed')
def wait_for_phase(ctx, name, phase, peer, timeout, since, forbid):
    peers = ctx.peers if peer == 'all' else [peer]
    if phase == 'failed':
        forbid = None
    return {item: wait_log(ctx, name, item, rf'\[OrderedStartup\] phase={phase}\b', timeout, since, forbid).group(0)
            for item in peers}


@block('session_identity', 'Read snapshot UUID, world hash, epoch and generation of the loaded session into variables.')
def session_identity(ctx, name):
    found = LOAD_IDENTITY.findall(ctx.log_text('host'))
    if not found:
        fail(name, 'precondition', 'host log has no LoadIdentity capture line; load a world first')
    ctx.vars['snapshot'], ctx.vars['world_key'] = found[-1]
    ctx.vars['epoch'] = ctx.vars['generation'] = 1
    if lobby_state(ctx, name, 'host') is not None:
        # Every load in the same processes raises the world epoch and generation.
        steps = mcp(ctx, name, 'host', 'game_read_ordered_world').get('native_steps', {})
        if type(steps.get('world_epoch')) is not int or type(steps.get('generation')) is not int:
            fail(name, 'postcondition', f'host ordered world has no epoch or generation: {steps}')
        ctx.vars['epoch'], ctx.vars['generation'] = steps['world_epoch'], steps['generation']
    return {key: ctx.vars[key] for key in ('snapshot', 'world_key', 'epoch', 'generation')}


# Leaving and failure

@block('leave', 'Press Leave game in the Multiplayer app; the peer queues its leave.', peer=REQUIRED,
       expect='leave_queued|leaving_shared_world|waiting_for_title')
def leave(ctx, name, peer, expect):
    app_widget(ctx, name, peer, 'leave')
    return {'phase': wait_log(ctx, name, peer, rf'\[OrderedStartup\] phase=({expect})\b', 30).group(0)}


@block('session_end', 'After another peer left, wait until this peer returned to the title. A peer whose '
       'session failed instead must leave through its Leave button.', peer=REQUIRED, timeout=120)
def session_end(ctx, name, peer, timeout):
    ended = wait_log(ctx, name, peer, r'\[OrderedStartup\] phase=(failed|waiting_for_title)\b', timeout, 'previous').group(1)
    if ended == 'waiting_for_title':
        return {'ended': 'returned to title without failure'}
    open_app(ctx, name, peer)
    leave(ctx, name, peer, 'leave_queued|leaving_shared_world|waiting_for_title')
    wait_log(ctx, name, peer, r'\[OrderedStartup\] phase=waiting_for_title\b', timeout, 'mark')
    return {'ended': 'failed, then left through Leave'}


@block('expect_widget_blocked', 'Check that a Multiplayer app widget refuses activation (disabled or hidden).',
       peer=REQUIRED, widget=REQUIRED)
def expect_widget_blocked(ctx, name, peer, widget):
    try:
        receipt = ctx.ui(peer).request('desktop_activate', {'target': f'app:{OWNER}:{widget}'})
    except AcceptanceError as error:
        if 'disabled or hidden' in str(error):
            return {'refused': str(error).split(';')[0]}
        fail(name, 'postcondition', f'{peer} {widget} failed for another reason: {error}')
    fail(name, 'postcondition', f'{peer} {widget} was accepted: {receipt}')


@block('kill_peer', 'Terminate the game process of one peer of this run (identity from its manifest).', peer=REQUIRED)
def kill_peer(ctx, name, peer):
    identity = ctx.manifest(peer)
    pid = identity['pid']
    query = (f"$p=Get-CimInstance Win32_Process -Filter 'ProcessId={pid}'; "
             f"if(-not $p){{'gone';exit 0}}; if($p.CommandLine -notlike '*{ctx.runner.summary['runtime_run_id']}*'){{'foreign';exit 2}}; "
             f"Stop-Process -Id {pid} -Force -Confirm:$false; 'stopped'")
    result = subprocess.run(['pwsh', '-NoProfile', '-Command', query], capture_output=True, text=True, timeout=30)
    state = result.stdout.strip()
    if result.returncode or state not in ('stopped', 'gone'):
        fail(name, 'action', f'{peer} pid={pid} not stopped: state={state!r} error={result.stderr.strip()!r}')
    return {'pid': pid, 'state': state}


@block('expect_log', 'Wait for a regex in a peer plugin log since the previous step started (since: mark, previous, chain or run).',
       peer=REQUIRED, pattern=REQUIRED, timeout=60, since='previous', forbid=None)
def expect_log(ctx, name, peer, pattern, timeout, since, forbid):
    return {'line': wait_log(ctx, name, peer, pattern, timeout, since, forbid).group(0)}


@block('expect_no_log', 'Watch a peer plugin log for a time span and fail if a regex appears '
       '(since: mark, previous, chain or run).',
       peer=REQUIRED, pattern=REQUIRED, seconds=10, since='mark')
def expect_no_log(ctx, name, peer, pattern, seconds, since):
    regex = re.compile(pattern)
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        hit = regex.search(ctx.log_text(peer, since))
        if hit:
            fail(name, 'postcondition', f'{peer} log has {hit.group(0)!r}')
        time.sleep(0.5)
    return {'clean_seconds': seconds}


@block('pause', 'Wait a fixed time, for example to let the simulation advance.', seconds=5)
def pause(ctx, name, seconds):
    time.sleep(seconds)
    return {'seconds': seconds}


# Diagnostic MCP actions (diagnostic plugin builds only)

def action_fields(ctx, name):
    if 'snapshot' not in ctx.vars:
        fail(name, 'precondition', 'no snapshot variable; run session_identity after the world loaded')
    return {'token': str(uuid.uuid4()), 'snapshot_uuid': ctx.vars['snapshot'],
            'epoch': ctx.vars.get('epoch', 1), 'generation': ctx.vars.get('generation', 1)}


@block('mcp', 'Call one Multiplayer MCP tool; save stores the result under a variable.',
       peer=REQUIRED, tool=REQUIRED, args=None, save=None)
def mcp_block(ctx, name, peer, tool, args, save):
    result = mcp(ctx, name, peer, tool, args)
    if save:
        ctx.vars[save] = result
    return {'result': result}


@block('chat', 'Send one chat message and wait until every reader shows it and the sender has it confirmed by all of '
       'them. readers defaults to all other peers. Works in the lobby and in a running world.',
       peer=REQUIRED, readers=None, timeout=30)
def chat(ctx, name, peer, readers, timeout):
    readers = readers or [other for other in ctx.peers if other != peer]
    text = f'{peer} {uuid.uuid4()}'
    sent = mcp(ctx, name, peer, 'game_send_chat', {'text': text})
    deadline = time.monotonic() + timeout
    while True:
        shown = {}
        for who in [peer, *readers]:
            shown[who] = [entry for entry in mcp(ctx, name, who, 'game_read_chat')['entries'] if entry['text'] == text]
        states = {who: [entry['delivery'] for entry in rows] for who, rows in shown.items()}
        if states == {peer: ['confirmed'], **{who: ['received'] for who in readers}}:
            return {'sequence': sent['sequence'], 'host_order': shown[peer][0]['host_order'], 'states': states}
        if 'failed' in states[peer] or time.monotonic() >= deadline:
            fail(name, 'postcondition', f'{peer} message not confirmed by {readers} within {timeout}s: {states}')
        time.sleep(0.5)


SAVE_COMPLETE = r'\[NativeSave\] Original file and companion complete after all acknowledgements'
SAVE_COVERED = r'\[NativeSave\] Client periodic request satisfied by the completed Host periodic save'


@block('autosave_now', 'Make the periodic autosave of one peer due now: the game opens its own autosave countdown '
       'on the next frame and runs the native save path (host save or client delegation). Waits until the host '
       'reports the completed shared save. A client request made before the snapshot of a running host save is '
       'covered by that save: covered=true then expects that report and no second save. Replaces waiting for the interval.',
       peer='host', timeout=300, covered=False)
def autosave_now(ctx, name, peer, timeout, covered):
    due = mcp(ctx, name, peer, 'game_native_autosave_due')
    if due.get('state') != 'autosave-timer-due':
        fail(name, 'action', f'{peer} autosave timer not set due: {due}')
    expected, forbidden = (SAVE_COVERED, SAVE_COMPLETE) if covered else (SAVE_COMPLETE, SAVE_COVERED)
    line = wait_log(ctx, name, 'host', expected, timeout, 'mark', rf'\[OrderedStartup\] phase=failed|{forbidden}').group(0)
    return {'due': due, 'covered' if covered else 'saved': line}


@block('select_service','Select a service row of a building in the native service window.',
       peer=REQUIRED, building=REQUIRED, ordinal=REQUIRED)
def select_service(ctx, name, peer, building, ordinal):
    key = f'{ctx.vars.get("world_key")}:world:building:{building}'
    return {'result': mcp(ctx, name, peer, 'game_native_service_select_ui',
                          dict(action_fields(ctx, name), key=key, ordinal=ordinal))}


@block('set_service_price', 'Change the price of the selected service row once; every peer must stay in sync.',
       peer=REQUIRED, building=REQUIRED, ordinal=REQUIRED, command='Increment', settle=15)
def set_service_price(ctx, name, peer, building, ordinal, command, settle):
    key = f'{ctx.vars.get("world_key")}:world:building:{building}'
    result = mcp(ctx, name, peer, 'game_native_service_price_ui',
                 dict(action_fields(ctx, name), key=key, ordinal=ordinal, command=command))
    expect_no_log(ctx, name, 'host', r'canonical command evidence differs|\[OrderedStartup\] phase=failed', settle)
    return {'result': result}


@block('set_service_sync', 'Toggle the sync checkbox of a service row once.',
       peer=REQUIRED, building=REQUIRED, ordinal=REQUIRED, expected_sync=REQUIRED, settle=10)
def set_service_sync(ctx, name, peer, building, ordinal, expected_sync, settle):
    key = f'{ctx.vars.get("world_key")}:world:building:{building}'
    result = mcp(ctx, name, peer, 'game_native_service_sync_ui',
                 dict(action_fields(ctx, name), key=key, ordinal=ordinal, expected_sync=expected_sync))
    expect_no_log(ctx, name, 'host', r'canonical command evidence differs|\[OrderedStartup\] phase=failed', settle)
    return {'result': result}


@block('gm', 'Show, Hire or Fire a game master through the native GM window.',
       peer=REQUIRED, command=REQUIRED, expected_count=REQUIRED)
def gm(ctx, name, peer, command, expected_count):
    return {'result': mcp(ctx, name, peer, 'game_native_gm_ui',
                          dict(action_fields(ctx, name), command=command, expected_count=expected_count))}


@block('campaign', 'Run one ad campaign window command (Show, SelectCampaign, Start).',
       peer=REQUIRED, command=REQUIRED, expected_type=-1)
def campaign(ctx, name, peer, command, expected_type):
    return {'result': mcp(ctx, name, peer, 'game_native_campaign_ui',
                          dict(action_fields(ctx, name), command=command, expected_type=expected_type))}


@block('release_planner', 'Run one release planner command (Show, SetMinor, SetHotfix, AllocatePayment).',
       peer=REQUIRED, command=REQUIRED, expected_type=REQUIRED, expected_funds=REQUIRED)
def release_planner(ctx, name, peer, command, expected_type, expected_funds):
    return {'result': mcp(ctx, name, peer, 'game_native_release_planner_ui',
                          dict(action_fields(ctx, name), command=command, expected_type=expected_type,
                               expected_funds=expected_funds))}


def pointer(ctx, name, peer, arguments, settle, bound=15):
    """Queue one synthetic gesture, wait up to bound seconds for its receipt, then let the game react for settle seconds."""
    token = str(uuid.uuid4())
    queued = mcp(ctx, name, peer, 'game_native_pointer', dict(arguments, token=token))
    # A window change completes inside the request; every other gesture queues at least one event.
    if queued.get('error') or (queued.get('total', 0) < 1 and not queued.get('done')):
        fail(name, 'action', f'{peer} pointer gesture not queued: {queued}')
    deadline = time.monotonic() + bound
    while True:
        receipt = mcp(ctx, name, peer, 'game_read_pointer', {'token': token})
        if receipt.get('done'):
            break
        if time.monotonic() >= deadline:
            fail(name, 'postcondition', f'{peer} pointer gesture not finished within {bound}s: {receipt}')
        time.sleep(0.2)
    if receipt.get('error') or receipt.get('sent') != receipt.get('total'):
        fail(name, 'postcondition', f'{peer} pointer gesture failed: {receipt}')
    time.sleep(settle)
    return {'receipt': receipt}


@block('click', 'Synthetic in-process mouse click at window pixels of a peer (no OS cursor, no focus). spacing is the '
       'number of frames between its events; 0 delivers move, press and release in one frame.',
       peer=REQUIRED, x=REQUIRED, y=REQUIRED, button='left', double=False, spacing=2, settle=1)
def click(ctx, name, peer, x, y, button, double, spacing, settle):
    return pointer(ctx, name, peer, {'action': 'double_click' if double else 'click', 'x': x, 'y': y, 'button': button,
                                     'spacing': spacing}, settle)


@block('drag', 'Synthetic press, move in 32 steps and release from (x, y) to (x2, y2) in a peer window.',
       peer=REQUIRED, x=REQUIRED, y=REQUIRED, x2=REQUIRED, y2=REQUIRED, button='left', settle=1)
def drag(ctx, name, peer, x, y, x2, y2, button, settle):
    return pointer(ctx, name, peer, {'action': 'drag', 'x': x, 'y': y, 'x2': x2, 'y2': y2, 'button': button}, settle)


@block('hover', 'Move the synthetic pointer to (x, y) in a peer window.', peer=REQUIRED, x=REQUIRED, y=REQUIRED, settle=0.5)
def hover(ctx, name, peer, x, y, settle):
    return pointer(ctx, name, peer, {'action': 'move', 'x': x, 'y': y}, settle)


@block('wheel', 'Turn the synthetic mouse wheel at (x, y) in a peer window; positive steps scroll up.',
       peer=REQUIRED, x=REQUIRED, y=REQUIRED, steps=REQUIRED, settle=0.5)
def wheel(ctx, name, peer, x, y, steps, settle):
    return pointer(ctx, name, peer, {'action': 'wheel', 'x': x, 'y': y, 'wheel': steps}, settle)


@block('key', 'Press and release one key by SDL scancode in a peer window (41 = Escape, 40 = Return).',
       peer=REQUIRED, scancode=REQUIRED, settle=0.5)
def key(ctx, name, peer, scancode, settle):
    return pointer(ctx, name, peer, {'action': 'key', 'scancode': scancode}, settle)


@block('sequence', 'Run up to 200 gestures and waits in a peer window under one receipt, for example a slot survey. '
       'Steps are native_pointer gestures (click, double_click, down, up, move, drag, wheel, key) or '
       '{"action": "wait", "frames": N}; one MCP job instead of one per gesture.', peer=REQUIRED, steps=REQUIRED, settle=1)
def sequence(ctx, name, peer, steps, settle):
    # Two frames per event plus every wait, at a pessimistic 20 frames per second, plus the job start.
    events = sum({'wait': 0, 'key': 2, 'double_click': 5, 'drag': 35}.get(step.get('action'), 3) for step in steps)
    frames = sum(step.get('frames', 0) for step in steps)
    return pointer(ctx, name, peer, {'action': 'sequence', 'steps': steps}, settle, bound=15 + (2 * events + frames) / 20)


@block('window', 'Set the client size of a peer window through SDL (captures at 1920x1080 borderless). '
       'Coordinate blocks assume 1280x720; set it back before clicking.', peer=REQUIRED, width=1280, height=720,
       bordered=True, settle=2)
def window(ctx, name, peer, width, height, bordered, settle):
    return pointer(ctx, name, peer, {'action': 'window', 'width': width, 'height': height, 'bordered': bordered}, settle)


# Evidence

def typed_actions(ctx, peer):
    """typed_actions section of a peer's diagnostic status; empty while the file is missing or mid-write."""
    path = ctx.runner.root / peer / 'profile/diagnostics/multiplayer/status.json'
    try:
        return json.loads(path.read_text(encoding='utf-8')).get('typed_actions', {})
    except (OSError, ValueError) as error:
        print(f'info: {peer} status not readable yet: {error}')
        return {}


@block('actions_confirmed', 'Wait until every peer holds at least count completed ordered actions of this session, '
       'all confirmed by every peer with outcome 1 and the same set on host and client.', count=REQUIRED, timeout=30)
def actions_confirmed(ctx, name, count, timeout):
    deadline = time.monotonic() + timeout
    while True:
        rows = {peer: {key: (row.get('confirmed'), row.get('outcome'))
                       for key, row in typed_actions(ctx, peer).get('ordered_completed_actions', {}).items()}
                for peer in ('host', 'client-1')}
        failed = {peer: [key[:8] for key, row in value.items() if row[0] and row[1] != 1] for peer, value in rows.items()}
        if any(failed.values()):
            fail(name, 'postcondition', f'ordered actions completed with an outcome other than 1: {failed}')
        if all(sum(1 for row in value.values() if row[0]) >= count for value in rows.values()):
            break
        if time.monotonic() >= deadline:
            fail(name, 'postcondition', f'{count} confirmed ordered actions not reached on every peer within {timeout}s: '
                 f'{ {peer: len(value) for peer, value in rows.items()} }')
        time.sleep(1)
    if set(rows['host']) != set(rows['client-1']):
        fail(name, 'postcondition', f'completed ordered actions differ: host only {sorted(set(rows["host"]) - set(rows["client-1"]))}, '
             f'client only {sorted(set(rows["client-1"]) - set(rows["host"]))}')
    return {'actions': len(rows['host'])}


@block('zone_ids_match', 'Check that the monster zones placed so far got the same zone ID and the same shared '
       'random state on every peer (diagnostic status of ui_monster_zone). count is the number of zones expected.',
       count=REQUIRED, timeout=30)
def zone_ids_match(ctx, name, count, timeout):
    deadline = time.monotonic() + timeout
    while True:
        rows = {}
        for peer in ('host', 'client-1'):
            operations = typed_actions(ctx, peer).get('ui_monster_zone', {}).get('operations', {})
            rows[peer] = {key: (op.get('local_zone_uid'), op.get('global_before'), op.get('confirmed'))
                          for key, op in operations.items()}
        ready = all(len(value) >= count and all(row[2] for row in value.values()) for value in rows.values())
        if ready:
            break
        if time.monotonic() >= deadline:
            fail(name, 'postcondition', f'{count} confirmed zones not reached on every peer within {timeout}s: '
                 f'{ {peer: len(value) for peer, value in rows.items()} }')
        time.sleep(1)
    differing = {key: {peer: rows[peer].get(key, (None, None))[:1] for peer in rows}
                 for key in rows['host'] if rows['host'][key][:2] != rows['client-1'].get(key, (None, None, None))[:2]}
    if differing:
        fail(name, 'postcondition', f'zone ID or shared random state differs between peers: {differing}')
    return {'zones': {key[:8]: rows['host'][key][0] for key in rows['host']}}


def default_rng_steps(seeded, current, limit=1_000_000):
    """xoshiro256 transitions from the seeded Default RNG words to the current words; None beyond limit."""
    mask = (1 << 64) - 1
    state, target = tuple(seeded), tuple(current)
    for steps in range(limit + 1):
        if state == target:
            return steps
        s0, s1, s2, s3 = state
        t = (s1 << 17) & mask
        s2 ^= s0
        s3 ^= s1
        s1 ^= s2
        s0 ^= s3
        s2 ^= t
        s3 = ((s3 << 45) | (s3 >> 19)) & mask
        state = (s0, s1, s2, s3)
    return None


def bootstrap_certificate(ctx, peer):
    """Newest step bootstrap certificate of a peer, or None while none is written."""
    files = sorted((ctx.runner.root / peer / 'profile/diagnostics').glob('step-bootstrap-certificate-*.json'),
                   key=lambda item: item.stat().st_mtime)
    if not files:
        print(f'info: {peer} has no step bootstrap certificate yet')
        return None
    try:
        return json.loads(files[-1].read_text(encoding='utf-8'))
    except (OSError, ValueError) as error:
        print(f'info: {peer} bootstrap certificate not readable yet: {error}')
        return None


@block('bootstrap_rng_match', 'Check that the newest step bootstrap certificates of host and client carry the same '
       'canonical hash and the same number of Default RNG draws between the agreed seed and the held world.',
       timeout=60)
def bootstrap_rng_match(ctx, name, timeout):
    deadline = time.monotonic() + timeout
    while True:
        certificates = {peer: bootstrap_certificate(ctx, peer) for peer in ('host', 'client-1')}
        if all(certificates.values()):
            break
        if time.monotonic() >= deadline:
            fail(name, 'precondition', f'bootstrap certificate missing within {timeout}s: '
                 f'{ {peer: bool(value) for peer, value in certificates.items()} }')
        time.sleep(1)
    steps = {peer: default_rng_steps(value['canonical']['seeded_words'], value['canonical']['default_rng'])
             for peer, value in certificates.items()}
    hashes = {peer: value['canonical_sha256'][:16] for peer, value in certificates.items()}
    if len(set(steps.values())) != 1 or len(set(hashes.values())) != 1:
        fail(name, 'postcondition', f'bootstrap differs between peers: Default RNG steps {steps}, canonical {hashes}')
    return {'default_rng_steps': steps['host'], 'canonical_sha256': hashes['host']}


DIGEST_COMPONENTS = re.compile(r'components=([\w,]+)')
# The plugin's hook backend refuses a game function that has no name in the generated Framework catalog
# (src/hooks/framework_catalog.inc). Such a hook never installs, so its feature silently falls back.
CATALOG_GAPS = re.compile(r'.*(?:not in the pinned Framework EXE catalog|has no pinned catalog name).*')


def status_digest(ctx, peer):
    """ordered_snapshot.state_digest of a peer's diagnostic status; None while the file is missing or mid-write."""
    path = ctx.runner.root / peer / 'profile/diagnostics/multiplayer/status.json'
    try:
        return json.loads(path.read_text(encoding='utf-8')).get('ordered_snapshot', {}).get('state_digest')
    except (OSError, ValueError) as error:
        print(f'info: {peer} status not readable yet: {error}')
        return None


def digest_mismatches(name, source, digests):
    """Fail with the differing component names when any peer reports a digest mismatch."""
    found = {peer: value['mismatch'] for peer, value in digests.items() if value and value.get('mismatch')}
    if found:
        parts = sorted({part for text in found.values() for match in DIGEST_COMPONENTS.findall(text) for part in match.split(',')})
        fail(name, 'postcondition', f'state digest differs ({source}): components {", ".join(parts) or "not named"}; {found}')


def catalog_gaps(name, ctx):
    """Fail when any peer log since the run started shows a hook target missing from the Framework catalog."""
    found = {peer: hits for peer in ctx.peers if (hits := CATALOG_GAPS.findall(ctx.log_text(peer)))}
    if found:
        fail(name, 'postcondition', f'hook target without a Framework catalog name: {found}')


@block('digest_equal', 'Check the per-tick world digest on every peer: the host agreed_tick advances by at least advance '
       'ticks and no peer reports a mismatch, in ordered_snapshot.state_digest of the status and in '
       'snapshot_barrier.state_digest of read_ordered_world. A mismatch names the differing components. '
       'It also fails when a peer log shows a hook the plugin could not install because its target has no '
       'Framework catalog name. peers names the peers still in the session; without it every started peer is read.',
       advance=3, timeout=60, peers=None)
def digest_equal(ctx, name, advance, timeout, peers):
    catalog_gaps(name, ctx)
    peers = peers or ctx.peers
    deadline = time.monotonic() + timeout
    start = None
    while True:
        digests = {peer: status_digest(ctx, peer) for peer in peers}
        digest_mismatches(name, 'status', digests)
        agreed = (digests.get('host') or {}).get('agreed_tick')
        if type(agreed) is int:
            if start is None:
                start = agreed
            elif agreed >= start + advance:
                break
        if time.monotonic() >= deadline:
            fail(name, 'postcondition', f'host agreed_tick did not advance by {advance} within {timeout}s: '
                 f'start={start} now={agreed} digest={digests}')
        time.sleep(1)
    live = {peer: mcp(ctx, name, peer, 'game_read_ordered_world').get('snapshot_barrier', {}).get('state_digest')
            for peer in peers}
    missing = [peer for peer, value in live.items() if not isinstance(value, dict)]
    if missing:
        fail(name, 'postcondition', f'read_ordered_world has no snapshot_barrier.state_digest on {missing}')
    digest_mismatches(name, 'read_ordered_world', live)
    ticks = {peer: value.get('tick') for peer, value in live.items()}
    components = {peer: value.get('components') or {} for peer, value in live.items()}
    # Components the plugin names as report-only warn without ending the session; they are reported and do
    # not fail the block.
    report_only = {key for value in live.values() for key in value.get('report_only') or ()}
    if len(set(ticks.values())) == 1:
        # Peers that report the same tick must hold the same hash for every component both could read.
        host = components['host']
        differing = sorted({key for peer, values in components.items() for key, value in values.items()
                            if key not in report_only and value is not None and host.get(key) is not None
                            and value != host[key]})
        if differing:
            fail(name, 'postcondition', f'state digest differs at tick {ticks["host"]}: components {", ".join(differing)}; {components}')
    unread = {peer: sorted(key for key, value in values.items() if value is None) for peer, values in components.items()}
    reported = {peer: value['report'] for peer, value in live.items() if value.get('report')}
    return {'agreed_tick': [start, live['host'].get('agreed_tick')], 'ticks': ticks,
            'unread': {peer: keys for peer, keys in unread.items() if keys}, 'reported': reported}


@block('screenshot', 'Capture the client area of a peer window without focus (PrintWindow).',
       peer=REQUIRED, path=REQUIRED)
def screenshot(ctx, name, peer, path):
    from window_capture import capture
    image = capture(ctx.manifest(peer)['pid'])
    target = Path(path) if Path(path).is_absolute() else ctx.runner.directory / path
    target.parent.mkdir(parents=True, exist_ok=True)
    image.save(target)
    return {'path': str(target), 'size': list(image.size)}


def substitute(value, variables):
    if isinstance(value, str):
        whole = re.fullmatch(r'\$\{(\w+)\}', value)
        if whole:
            return variables[whole.group(1)]
        return re.sub(r'\$\{(\w+)\}', lambda m: str(variables[m.group(1)]), value)
    if isinstance(value, list):
        return [substitute(item, variables) for item in value]
    if isinstance(value, dict):
        return {key: substitute(item, variables) for key, item in value.items()}
    return value


def run_step(ctx, step):
    """Run one chain step: resolve parameters, mark the logs, run the block, return its evidence."""
    definition = BLOCKS.get(step.get('block'))
    if definition is None:
        raise BlockError(f'unknown block {step.get("block")!r}; known: {", ".join(sorted(BLOCKS))}')
    given = {key: value for key, value in step.items() if key not in ('block', 'name', 'note')}
    unknown = set(given) - set(definition.params)
    if unknown:
        raise BlockError(f'{definition.name}: unknown parameters {sorted(unknown)}; allowed {sorted(definition.params)}')
    try:
        given = substitute(given, ctx.vars)
    except KeyError as error:
        raise BlockError(f'{definition.name}: variable {error} is not set by an earlier step') from error
    params = {}
    for key, default in definition.params.items():
        if key in given:
            params[key] = given[key]
        elif default is REQUIRED:
            raise BlockError(f'{definition.name}: parameter {key} is required')
        else:
            params[key] = default
    ctx.mark()
    return definition.run(ctx, step.get('name', definition.name), **params)


def describe():
    lines = []
    for item in sorted(BLOCKS.values(), key=lambda b: b.name):
        params = ', '.join(key if default is REQUIRED else f'{key}={json.dumps(default)}' for key, default in item.params.items())
        lines.append(f'{item.name}({params})\n    {item.doc}')
    return '\n'.join(lines)


__all__ = ['BLOCKS', 'Block', 'BlockError', 'Context', 'describe', 'run_step', 'extract_result']
