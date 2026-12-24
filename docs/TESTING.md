# Native multiplayer tests

Use the existing owned local launcher and MCP bridge. Tests do not use desktop
input, another player's process, or private save profiles.

## Shared New World flow

Start two instances with `tools/framework_local_test.py` (`--host-mod` and `--client-mod` add another mod to one of them). Retain its `run.json`,
the frozen plugin DLL and the Framework DLL checksum. Each launch deletes older
directories under `<test-root>/runs` so that `--keep-runs` (default 3) remain,
including the previous run; a run with a live process stays. Then run:

```powershell
python -B -X utf8 tools/lobby_ui/creation_acceptance.py `
  --test-root <owned-run-root> `
  --expected-run-id <run-id> `
  --candidate-binary <frozen-plugin-dll> `
  --framework-sha256 <framework-dll-sha256> `
  --desktop-proof docs/evidence/lobby-desktop-native.json `
  --handoff-proof docs/evidence/lobby-creation-handoff-native.json
```

The script connects both peers, opens the Host's original New Game wizard,
selects the required native icon and world type if unset, assigns unallocated
Player Appeal points through the original Plus button, confirms its five
pages, invokes Create once, and waits for both peers to acknowledge the same
snapshot. It also checks the in-game Desktop visibility and Mods entry.
No stdin confirmation is required. Existing selections stay unchanged.

The two optional proof arguments retain previously accepted Desktop gestures
and wizard cancellation behavior. Omit them only when that behavior changed
and needs fresh native acceptance.

Each step waits for an actual game acknowledgement. A timeout or contradictory
mutation result stops the sequence without replaying the action. The retained
acceptance summary identifies the failed step, exact process, response files
and captured game frames under `artifacts/acceptance/`.

The script leaves the owned instances open for inspection. Stop them through
`tools/framework_local_test.py --stop --test-root <launcher-root>`.

## Lab chains

A chain is a short JSON file that combines lab blocks. Each block is one
interaction with a precondition, one action and a postcondition (a plugin log
line, a Framework receipt or MCP state). The runner stops at the first failed
check and never replays an action. Blocks use Framework requests, the
Multiplayer MCP mailbox and synthetic in-process input only; nobody needs to be
at the PC, and the OS cursor and window focus stay untouched.

Start the two instances with `tools/framework_local_test.py`, then run a chain:

```powershell
python -X utf8 tools/e2e/chain.py tools/e2e/chains/lobby_load.json --set world_name="MP Test" --set save_source=<folder with a copy of the save>
```

Without `--run-id` the runner uses `_MPTest/fl/run.json`. The result is
`artifacts/chains/<chain>-<UTC>/result.json`: every step with its parameters,
state, evidence and the first error. `--list` prints all blocks and their
parameters. The lab runs the same DLL as players. The MCP mailbox, probe
operations and synthetic input open only in a profile that
`tools/framework_local_test.py` started with its test configuration; in any
other profile only the Framework and log blocks work (`open_app`, `host_lobby`,
`join_lobby`, `refresh_worlds`, `select_saved_world` (chooses the save and starts it), `wait_for_phase`,
`leave`, `kill_peer`, `expect_log`).

Chain format:

```json
{
  "name": "host-kill-loading",
  "description": "What the chain proves and which --set variables it needs.",
  "steps": [
    {"include": "lobby.json"},
    {"block": "select_saved_world", "row": 0},
    {"block": "wait_for_phase", "peer": "client-1", "phase": "loading_shared_world"},
    {"block": "kill_peer", "peer": "host"}
  ]
}
```

`include` inserts another chain from the same folder. `${name}` inserts a
variable from `--set` or from an earlier block (`session_identity` sets
`snapshot`, `world_key`, `epoch` and `generation`). A chain's `"defaults"`
object gives variables a value that `--set` overrides; an including chain's
defaults win over those of the chains it includes (`lobby_load.json` sets
`load_timeout` to 300 s; `--set load_timeout=900` raises it for a slow world). Wait blocks read the log
from the start of the previous step, so a line written during the action before
them counts. `"since": "chain"` reads from the start of the chain, and
`"since": "run"` reads the whole log.

New worlds start in the tutorial, which locks most tools. To test tools, load
an existing save, and start the instances with `--metagame-fixture` pointing at
a receipt for a `metagame.vrt` under `_MPTest` with `finishedTutorial "true"`.
With that profile, `new_world_finished_tutorial` creates a world together and
`bootstrap_rng_match` compares the Default RNG step count of both bootstrap
certificates. Its divergence depends on frame timing; run it under CPU load.

Every chain that ends in a shared world runs `digest_equal` last. The leave
chains run it before the leave and again for the players who stay, named in
`peers`. `members_leave_one_by_one` needs an instance started with
`--players 3`. The block passes when the host `agreed_tick` of the
per-tick world digest advances (default 3 ticks within 60 s) and no peer
reports a `mismatch`, in the status file and in `read_ordered_world`. A
failure names the differing digest components. It also fails when a peer log
shows a hook the plugin refused because its target has no name in the
generated Framework catalog (`src/hooks/framework_catalog.inc`); that covers
every hook the chain's features install, not hooks of features it never starts.

The typed lab API addresses the game by UI element and reads its state without
logs. `ui_list` returns the native UI tree (action bars, tabs, content, controls)
with stable ids such as `bar:Edit/tab:Buildings`; `ui_state`, `ui_click` and
`tool_select` act on those ids and return a `confirmed` flag; `state_world`,
`state_session`, `state_digest` and `state_tool` are the typed reads. Every
operation is declared in `src/lab/op_specs.cpp`, and `tools/mcp/lab_api_ops.json`
is generated from it (`test_lab_api --dump <path>`); the blocks are in
`tools/e2e/lab_api_blocks.py`. All of it answers only in a lab profile, paused or
running. A tab, a slot or another control below a content pane is pressed with
one synthetic click at the element's centre (from the layout rectangle `ui_list`
reports and the window size). A tab is confirmed when it reads active, a slot by
the changed cursor behavior of `state_tool`. The Default tool (Interact slot 0)
changes nothing while the Default behavior already runs, so `tool_select` with
`"cursor": "default"` skips the click then and otherwise waits for the Default
behavior. A hidden bar or a hidden ancestor refuses the click. `ui_raw` dumps an element's native object, or the object one of its
pointer fields points to (`follow`), to find fields.

Synthetic input (`click`, `drag`, `hover`, `wheel`, `key`) uses the MCP tool
`game_native_pointer`. It feeds SDL's own device ingress on the game thread,
one event every two frames, at window pixels of the 1280x720 lab window. A
`spacing` of 0 on `click` sends the move, press and release in one frame, so the
game reads them in one input drain, as a fast physical click within one tick.
`screenshot` captures a window without focus, so coordinates can be read from
the image. Each input block starts one MCP job (about 10 s); `sequence` runs up
to 200 gestures and `{"action": "wait", "frames": N}` steps under one job, for
surveys such as `tool_survey`. Escape with no window or tool open brings up the
game menu, which swallows the next click: send one Escape per open window.

To add a block, write a function in `tools/e2e/lab_blocks.py` and register it
with `@block(name, description, **parameters)`; `REQUIRED` marks a mandatory
parameter. Check the precondition first, act once, then check the
postcondition with `wait_log`, `expect_no_log` or an MCP read. End every
failed check with `fail(name, 'precondition' | 'action' | 'postcondition',
detail)` so the result names the block, the condition and the evidence.

## Fast regressions

```powershell
python -B -X utf8 -m unittest discover -s test/lobby_ui -p test_wizard_automation.py
```

The automation tests exercise the production driver with controlled MCP replies:
exactly-once mutations, preserved selections and allocations, delayed pages,
disabled buttons, map generation, invalid state and uncertain responses. They verify the driver;
the two-instance run proves the actual game behavior. Neither proves separate
Steam accounts, the remaining gameplay action families or acceptable FPS.
