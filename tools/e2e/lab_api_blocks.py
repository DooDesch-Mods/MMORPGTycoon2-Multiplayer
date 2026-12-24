"""Lab blocks on the typed lab API: UI elements by id and game state by typed read.

These blocks replace pixel clicks and log regexes. They address the game's UI tree through the ui_* and
tool_select operations and decide on the state_* operations, so a chain never parses a log to learn what the
game is doing. An action block succeeds only when the plugin reports the result confirmed; it never presses
twice, so a timeout is reported with the last state instead of repeating the press.

Importing this module registers the blocks next to those of lab_blocks.
"""
import time
import uuid

from lab_blocks import REQUIRED, block, fail, mcp

POLL_SECONDS = 0.5


def read(ctx, name, peer, op, arguments=None):
    return mcp(ctx, name, peer, f'game_{op}', arguments or {})


def lookup(value, path):
    """Follow a dotted path through objects and lists; None when a step is missing."""
    for step in path.split('.'):
        if isinstance(value, dict):
            value = value.get(step)
        elif isinstance(value, list) and step.isdigit() and int(step) < len(value):
            value = value[int(step)]
        else:
            return None
    return value


def wait_for(timeout, probe):
    """Call probe until it returns (True, evidence) or the time is up; returns the last evidence."""
    deadline = time.monotonic() + timeout
    while True:
        done, evidence = probe()
        if done or time.monotonic() >= deadline:
            return done, evidence
        time.sleep(POLL_SECONDS)


@block('ui_list', 'List the native UI tree of a peer (action bars, tabs, content, controls) with stable ids; '
       'save stores the node list under a variable.', peer=REQUIRED, bar=None, visible_only=False, save=None)
def ui_list(ctx, name, peer, bar, visible_only, save):
    arguments = {'visible_only': visible_only}
    if bar:
        arguments['bar'] = bar
    result = read(ctx, name, peer, 'ui_list', arguments)
    if save:
        ctx.vars[save] = result['nodes']
    return {'count': result['count'], 'problems': result.get('problems', [])}


@block('expect_ui', 'Check fields of one UI element by id, for example {"active": true, "visible": true}; waits up to '
       'timeout seconds for them to hold.', peer=REQUIRED, id=REQUIRED, expect=REQUIRED, timeout=0)
def expect_ui(ctx, name, peer, id, expect, timeout):
    def probe():
        try:
            node = read(ctx, name, peer, 'ui_state', {'id': id})['node']
        except Exception as error:
            return False, {'error': str(error)}
        return all(node.get(key) == value for key, value in expect.items()), node
    done, node = wait_for(timeout, probe)
    if not done:
        fail(name, 'postcondition', f'{peer} element {id} does not match {expect}: {node}')
    return {'node': node}


def cursor_changed(ctx, name, peer, before):
    """Poll probe: the cursor behavior differs from the one read before the press."""
    def probe():
        cursor = read(ctx, name, peer, 'state_tool').get('cursor')
        if not isinstance(cursor, dict):
            return False, cursor
        changed = (cursor.get('current'), cursor.get('desired')) != ((before or {}).get('current'), (before or {}).get('desired'))
        return changed, cursor
    return probe


def cursor_default(ctx, name, peer):
    """Poll probe: the cursor runs the idle Default behavior."""
    def probe():
        cursor = read(ctx, name, peer, 'state_tool').get('cursor')
        return isinstance(cursor, dict) and cursor.get('idle_default') is True, cursor
    return probe


@block('ui_click', 'Press a UI element by id with one click at its centre. A tab is confirmed when it is active; a '
       'control below a content pane is confirmed when the cursor behavior changes (wait seconds). Works in a running '
       'world. Never presses twice.',
       peer=REQUIRED, id=REQUIRED, wait=10)
def ui_click(ctx, name, peer, id, wait):
    result = read(ctx, name, peer, 'ui_click', {'id': id, 'token': str(uuid.uuid4())})
    # A queued tab click is confirmed by the tab turning active, a queued control click by the cursor.
    if result.get('queued') is True and 'tab' not in result:
        before = result.get('cursor_before')
        done, cursor = wait_for(wait, cursor_changed(ctx, name, peer, before))
        if not done:
            fail(name, 'postcondition', f'{peer} click on {id} did not change the cursor within {wait}s: '
                 f'before={before} now={cursor} press={result}')
        return {'queued': True, 'center': result.get('center'), 'cursor_before': before, 'cursor_after': cursor}

    def probe():
        node = read(ctx, name, peer, 'ui_state', {'id': id})['node']
        return node.get('active') is True, node
    if result.get('confirmed') is not True:
        done, node = wait_for(wait, probe)
        if not done:
            fail(name, 'postcondition', f'{peer} element {id} not confirmed within {wait}s: press={result} now={node}')
    return {'pressed': result.get('pressed'), 'after': result.get('after')}


@block('tool_select', 'Select a toolbar family on a peer through the typed API and wait until its tab is active and its '
       'content ready; returns the slots listed below it. With slot the slot is clicked once afterwards and the block waits '
       'until the cursor behavior changes. cursor="default" names a slot that selects the idle Default behavior (Interact '
       'slot 0): it is not clicked when that behavior is already current, else the block waits for it.',
       peer=REQUIRED, family=REQUIRED, slot=None, cursor=None, wait=10)
def tool_select(ctx, name, peer, family, slot, cursor, wait):
    if cursor not in (None, 'default'):
        fail(name, 'precondition', f'cursor must be omitted or "default", not {cursor!r}')
    if cursor == 'default' and slot is None:
        fail(name, 'precondition', 'cursor="default" needs the slot of the Default tool')
    result = read(ctx, name, peer, 'tool_select', {'family': family, 'token': str(uuid.uuid4())})

    def probe():
        tool = read(ctx, name, peer, 'state_tool')
        active = [tab['name'] for tab in tool['active_tabs']]
        return family in active, active
    if result.get('confirmed') is not True:
        done, active = wait_for(wait, probe)
        if not done:
            fail(name, 'postcondition', f'{peer} family {family} not active within {wait}s: press={result} active={active}')
    evidence = {'pressed': result.get('pressed'), 'slots': [item['id'] for item in result.get('slots', [])]}
    if slot is None:
        return evidence
    if cursor == 'default':
        current = read(ctx, name, peer, 'state_tool').get('cursor')
        if isinstance(current, dict) and current.get('idle_default') is True:
            # The Default behavior is already current, so the slot click would change nothing; it is not pressed.
            evidence.update(slot_pressed=False, cursor_after=current)
            return evidence
    clicked = read(ctx, name, peer, 'tool_select', {'family': family, 'slot': slot, 'token': str(uuid.uuid4())})
    before = clicked.get('cursor_before')
    probe = cursor_default(ctx, name, peer) if cursor == 'default' else cursor_changed(ctx, name, peer, before)
    done, after = wait_for(wait, probe)
    if not done:
        expected = 'select the Default cursor' if cursor == 'default' else 'change the cursor'
        fail(name, 'postcondition', f'{peer} slot {slot} of {family} did not {expected} within {wait}s: '
             f'before={before} now={after} press={clicked}')
    evidence.update(slot_pressed=True, slot_id=clicked.get('slot_id'), center=clicked.get('center'), cursor_before=before,
                    cursor_after=after)
    return evidence


@block('read_state', 'Read one typed game-state operation (state_world, state_session, state_digest, state_tool) '
       'of a peer; save stores the result under a variable.', peer=REQUIRED, op=REQUIRED, save=None)
def read_state(ctx, name, peer, op, save):
    if op not in ('state_world', 'state_session', 'state_digest', 'state_tool'):
        fail(name, 'precondition', f'{op} is not a typed state operation')
    result = read(ctx, name, peer, op)
    if save:
        ctx.vars[save] = result
    return result


@block('expect_state', 'Check one field of a typed state operation by dotted path, for example op state_session, '
       'path role, equals host; waits up to timeout seconds.', peer=REQUIRED, op=REQUIRED, path=REQUIRED, equals=REQUIRED, timeout=0)
def expect_state(ctx, name, peer, op, path, equals, timeout):
    if op not in ('state_world', 'state_session', 'state_digest', 'state_tool'):
        fail(name, 'precondition', f'{op} is not a typed state operation')

    def probe():
        value = lookup(read(ctx, name, peer, op), path)
        return value == equals, value
    done, value = wait_for(timeout, probe)
    if not done:
        fail(name, 'postcondition', f'{peer} {op}.{path} is {value!r}, expected {equals!r}')
    return {'value': value}


@block('digests_agree', 'Read state_digest on every peer: no peer reports a mismatch, and either peers at the same tick '
       'hold the same hash for every component they both read or, in a running world where the peers are read at '
       'different ticks, the host agreed_tick advances by at least advance ticks; waits up to timeout seconds.',
       advance=3, timeout=30)
def digests_agree(ctx, name, advance, timeout):
    agreed_start = []

    def probe():
        digests = {peer: read(ctx, name, peer, 'state_digest').get('state_digest') for peer in ctx.peers}
        missing = [peer for peer, digest in digests.items() if not isinstance(digest, dict)]
        if missing:
            return False, f'no state_digest on {missing}'
        mismatches = {peer: digest['mismatch'] for peer, digest in digests.items() if digest.get('mismatch')}
        if mismatches:
            fail(name, 'postcondition', f'state digest mismatch: {mismatches}')
        ticks = {peer: digest.get('tick') for peer, digest in digests.items()}
        if len(set(ticks.values())) != 1:
            # The host compares every peer digest per tick and advances agreed_tick only on a match.
            agreed = (digests.get('host') or {}).get('agreed_tick')
            if type(agreed) is not int:
                return False, f'peers are at different ticks and the host reports no agreed_tick: {ticks}'
            if not agreed_start:
                agreed_start.append(agreed)
            if agreed < agreed_start[0] + advance:
                return False, f'peers are at different ticks and host agreed_tick {agreed} has not advanced by {advance} from {agreed_start[0]}: {ticks}'
            return True, {'ticks': ticks, 'agreed_tick': [agreed_start[0], agreed]}
        components = {peer: digest.get('components') or {} for peer, digest in digests.items()}
        first = next(iter(components.values()))
        differing = sorted({key for values in components.values() for key, value in values.items()
                            if value is not None and first.get(key) is not None and value != first[key]})
        if differing:
            fail(name, 'postcondition', f'state digest differs at tick {next(iter(ticks.values()))}: {differing}')
        return True, {'ticks': ticks, 'unread': {peer: sorted(key for key, value in values.items() if value is None)
                                                 for peer, values in components.items()}}
    done, evidence = wait_for(timeout, probe)
    if not done:
        fail(name, 'postcondition', f'digests not comparable within {timeout}s: {evidence}')
    return evidence
