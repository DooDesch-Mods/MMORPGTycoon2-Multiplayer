"""The lab API blocks against a scripted runner: confirmation rules, no double press, typed state checks."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
for sub in ('tools', 'tools/mcp', 'tools/e2e'):
    sys.path.insert(0, str(ROOT / sub))

import lab_api_blocks
import lab_blocks
from lab_blocks import BLOCKS, BlockError, Context, run_step

lab_api_blocks.POLL_SECONDS = 0.01


class ScriptedRunner:
    """Answers game_<op> calls from per-op queues; the last answer repeats."""

    def __init__(self, answers, peers=('host',)):
        self.answers = {op: list(items) for op, items in answers.items()}
        self.calls = []
        self.manifests = {peer: None for peer in peers}
        self.root = Path('.')

    def single(self, label, peer, tool, arguments=None):
        self.calls.append((peer, tool, arguments))
        queue = self.answers.get((tool, peer)) or self.answers[tool]
        return queue.pop(0) if len(queue) > 1 else queue[0]

    def presses(self, tool):
        return [call for call in self.calls if call[1] == tool]


def run(runner, **step):
    return run_step(Context(runner=runner), step)


class LabApiBlocks(unittest.TestCase):
    def test_blocks_are_registered_with_docs(self):
        for name in ('ui_list', 'expect_ui', 'ui_click', 'tool_select', 'read_state', 'expect_state', 'digests_agree'):
            self.assertIn(name, BLOCKS)
            self.assertTrue(BLOCKS[name].doc)
        self.assertFalse({'x', 'y'} & {key for name in ('ui_click', 'tool_select', 'expect_ui') for key in BLOCKS[name].params})

    def test_confirmed_press_needs_no_wait(self):
        runner = ScriptedRunner({'game_ui_click': [{'confirmed': True, 'pressed': True, 'after': {'active': True}}]})
        evidence = run(runner, block='ui_click', peer='host', id='bar:Edit/tab:Network')
        self.assertTrue(evidence['pressed'])
        self.assertEqual(len(runner.presses('game_ui_click')), 1)
        self.assertEqual(runner.presses('game_ui_state'), [])
        call = runner.presses('game_ui_click')[0][2]
        self.assertEqual(call['id'], 'bar:Edit/tab:Network')
        self.assertRegex(call['token'], r'^[0-9a-f-]{36}$')

    def test_pending_press_waits_for_the_element_and_never_presses_again(self):
        runner = ScriptedRunner({'game_ui_click': [{'confirmed': False, 'pressed': True}],
                                 'game_ui_state': [{'node': {'active': False}}, {'node': {'active': False}}, {'node': {'active': True}}]})
        run(runner, block='ui_click', peer='host', id='bar:Edit/tab:Network', wait=5)
        self.assertEqual(len(runner.presses('game_ui_click')), 1)
        self.assertEqual(len(runner.presses('game_ui_state')), 3)

    def test_queued_tab_click_waits_for_the_tab_not_the_cursor(self):
        runner = ScriptedRunner({'game_ui_click': [{'confirmed': False, 'pressed': True, 'queued': True, 'tab': 'Network'}],
                                 'game_ui_state': [{'node': {'active': False}}, {'node': {'active': True}}]})
        run(runner, block='ui_click', peer='host', id='bar:Edit/tab:Network', wait=5)
        self.assertEqual(len(runner.presses('game_ui_click')), 1)
        self.assertEqual(len(runner.presses('game_ui_state')), 2)
        self.assertEqual(runner.presses('game_state_tool'), [])

    def test_unconfirmed_press_fails_with_the_last_state(self):
        runner = ScriptedRunner({'game_ui_click': [{'confirmed': False, 'pressed': True}],
                                 'game_ui_state': [{'node': {'active': False, 'name': 'Network'}}]})
        with self.assertRaises(BlockError) as caught:
            run(runner, block='ui_click', peer='host', id='bar:Edit/tab:Network', wait=0.05)
        self.assertIn('not confirmed', str(caught.exception))
        self.assertIn("'name': 'Network'", str(caught.exception))
        self.assertEqual(len(runner.presses('game_ui_click')), 1)

    def test_tool_select_waits_for_the_family_tab(self):
        runner = ScriptedRunner({'game_tool_select': [{'confirmed': False, 'pressed': True, 'slots': [{'id': 'slot1'}]}],
                                 'game_state_tool': [{'active_tabs': [{'name': 'Network'}]}, {'active_tabs': [{'name': 'Buildings'}]}]})
        evidence = run(runner, block='tool_select', peer='host', family='Buildings', wait=5)
        self.assertEqual(evidence['slots'], ['slot1'])
        self.assertEqual(len(runner.presses('game_tool_select')), 1)

    def test_control_click_is_confirmed_by_the_cursor_and_never_repeated(self):
        before = {'current': 'a', 'desired': 'a'}
        runner = ScriptedRunner({'game_ui_click': [{'confirmed': False, 'queued': True, 'center': {'x': 1, 'y': 2}, 'cursor_before': before}],
                                 'game_state_tool': [{'cursor': before}, {'cursor': before}, {'cursor': {'current': 'b', 'desired': 'a'}}]})
        evidence = run(runner, block='ui_click', peer='host', id='bar:Edit/content:Interact/16e1560:1', wait=5)
        self.assertTrue(evidence['queued'])
        self.assertEqual(evidence['cursor_after']['current'], 'b')
        self.assertEqual(len(runner.presses('game_ui_click')), 1)

    def test_control_click_without_a_cursor_change_fails(self):
        cursor = {'cursor': {'current': 'a', 'desired': 'a'}}
        runner = ScriptedRunner({'game_ui_click': [{'confirmed': False, 'queued': True, 'cursor_before': cursor['cursor']}],
                                 'game_state_tool': [cursor]})
        with self.assertRaisesRegex(BlockError, 'did not change the cursor'):
            run(runner, block='ui_click', peer='host', id='bar:Edit/content:Interact/16e1560:1', wait=0.05)
        self.assertEqual(len(runner.presses('game_ui_click')), 1)

    def test_tool_select_slot_presses_once_after_the_tab(self):
        before = {'current': 'a', 'desired': 'a'}
        runner = ScriptedRunner({'game_tool_select': [{'confirmed': True, 'pressed': True, 'slots': [{'id': 's0'}, {'id': 's1'}]},
                                                      {'confirmed': False, 'slot_id': 's1', 'queued': True, 'cursor_before': before}],
                                 'game_state_tool': [{'cursor': {'current': 'b', 'desired': 'a'}}]})
        evidence = run(runner, block='tool_select', peer='host', family='Interact', slot=1, wait=5)
        self.assertEqual(evidence['slot_id'], 's1')
        calls = [call[2] for call in runner.presses('game_tool_select')]
        self.assertEqual(len(calls), 2)
        self.assertNotIn('slot', calls[0])
        self.assertEqual(calls[1]['slot'], 1)
        self.assertNotEqual(calls[0]['token'], calls[1]['token'])

    def test_tool_select_default_slot_is_not_pressed_when_the_default_cursor_runs(self):
        idle = {'current': 'd', 'desired': 'd', 'idle_default': True}
        runner = ScriptedRunner({'game_tool_select': [{'confirmed': True, 'pressed': False, 'slots': [{'id': 's0'}]}],
                                 'game_state_tool': [{'cursor': idle}]})
        evidence = run(runner, block='tool_select', peer='host', family='Interact', slot=0, cursor='default', wait=5)
        self.assertFalse(evidence['slot_pressed'])
        self.assertEqual(len(runner.presses('game_tool_select')), 1)

    def test_tool_select_default_slot_presses_once_and_waits_for_the_default_cursor(self):
        tool = {'current': 't', 'desired': 't', 'idle_default': False}
        idle = {'current': 'd', 'desired': 'd', 'idle_default': True}
        runner = ScriptedRunner({'game_tool_select': [{'confirmed': True, 'pressed': False, 'slots': [{'id': 's0'}]},
                                                      {'confirmed': False, 'slot_id': 's0', 'queued': True, 'cursor_before': tool}],
                                 'game_state_tool': [{'cursor': tool}, {'cursor': tool}, {'cursor': idle}]})
        evidence = run(runner, block='tool_select', peer='host', family='Interact', slot=0, cursor='default', wait=5)
        self.assertTrue(evidence['slot_pressed'])
        self.assertTrue(evidence['cursor_after']['idle_default'])
        self.assertEqual(len(runner.presses('game_tool_select')), 2)

    def test_tool_select_default_slot_fails_without_the_default_cursor(self):
        tool = {'current': 't', 'desired': 't', 'idle_default': False}
        runner = ScriptedRunner({'game_tool_select': [{'confirmed': True, 'slots': [{'id': 's0'}]},
                                                      {'confirmed': False, 'queued': True, 'cursor_before': tool}],
                                 'game_state_tool': [{'cursor': tool}]})
        with self.assertRaisesRegex(BlockError, 'did not select the Default cursor'):
            run(runner, block='tool_select', peer='host', family='Interact', slot=0, cursor='default', wait=0.05)
        with self.assertRaisesRegex(BlockError, 'cursor must be omitted'):
            run(runner, block='tool_select', peer='host', family='Interact', slot=0, cursor='other')

    def test_tool_select_failure_names_the_active_tabs(self):
        runner = ScriptedRunner({'game_tool_select': [{'confirmed': False, 'pressed': True}],
                                 'game_state_tool': [{'active_tabs': [{'name': 'Network'}]}]})
        with self.assertRaisesRegex(BlockError, "active=\\['Network'\\]"):
            run(runner, block='tool_select', peer='host', family='Buildings', wait=0.05)

    def test_expect_state_follows_a_path(self):
        runner = ScriptedRunner({'game_state_session': [{'role': 'client'}, {'role': 'host', 'snapshot': {'stages': [{'name': 'a'}]}}]})
        run(runner, block='expect_state', peer='host', op='state_session', path='role', equals='host', timeout=5)
        run(runner, block='expect_state', peer='host', op='state_session', path='snapshot.stages.0.name', equals='a')
        with self.assertRaisesRegex(BlockError, "is 'host', expected 'client'"):
            run(runner, block='expect_state', peer='host', op='state_session', path='role', equals='client')
        with self.assertRaisesRegex(BlockError, 'not a typed state operation'):
            run(runner, block='expect_state', peer='host', op='read_native_lobby', path='x', equals=1)

    def test_digests_agree(self):
        agree = {'tick': 9, 'mismatch': '', 'components': {'buildings': 'aa', 'paths': 'bb', 'objects': None}}
        runner = ScriptedRunner({'game_state_digest': [{'state_digest': agree}]}, peers=('host', 'client'))
        evidence = run(runner, block='digests_agree', timeout=1)
        self.assertEqual(evidence['ticks'], {'host': 9, 'client': 9})
        self.assertEqual(evidence['unread']['host'], ['objects'])

        differ = ScriptedRunner({'game_state_digest': [{'state_digest': agree}, {'state_digest': dict(agree, components={'buildings': 'zz'})}]},
                                peers=('host', 'client'))
        with self.assertRaisesRegex(BlockError, "differs at tick 9: \\['buildings'\\]"):
            run(differ, block='digests_agree', timeout=1)

        mismatch = ScriptedRunner({'game_state_digest': [{'state_digest': dict(agree, mismatch='components=paths')}]})
        with self.assertRaisesRegex(BlockError, 'mismatch'):
            run(mismatch, block='digests_agree', timeout=1)

        skewed = ScriptedRunner({'game_state_digest': [{'state_digest': agree}],
                                 ('game_state_digest', 'client'): [{'state_digest': dict(agree, tick=10)}]}, peers=('host', 'client'))
        with self.assertRaisesRegex(BlockError, 'different ticks'):
            run(skewed, block='digests_agree', timeout=0.05)

        running = ScriptedRunner({('game_state_digest', 'host'): [{'state_digest': dict(agree, agreed_tick=100)},
                                                                  {'state_digest': dict(agree, agreed_tick=101)},
                                                                  {'state_digest': dict(agree, agreed_tick=103)}],
                                  ('game_state_digest', 'client'): [{'state_digest': dict(agree, tick=12)}]}, peers=('host', 'client'))
        evidence = run(running, block='digests_agree', timeout=5)
        self.assertEqual(evidence['agreed_tick'], [100, 103])

        stalled = ScriptedRunner({('game_state_digest', 'host'): [{'state_digest': dict(agree, agreed_tick=100)}],
                                  ('game_state_digest', 'client'): [{'state_digest': dict(agree, tick=12)}]}, peers=('host', 'client'))
        with self.assertRaisesRegex(BlockError, 'has not advanced'):
            run(stalled, block='digests_agree', timeout=0.05)

    def test_expect_ui_matches_fields(self):
        runner = ScriptedRunner({'game_ui_state': [{'node': {'active': False, 'visible': True}}, {'node': {'active': True, 'visible': True}}]})
        evidence = run(runner, block='expect_ui', peer='host', id='a', expect={'active': True, 'visible': True}, timeout=5)
        self.assertTrue(evidence['node']['active'])
        with self.assertRaisesRegex(BlockError, 'does not match'):
            run(runner, block='expect_ui', peer='host', id='a', expect={'visible': False})


if __name__ == '__main__':
    unittest.main()
