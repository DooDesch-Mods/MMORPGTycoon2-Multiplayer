"""The typed lab API: schemas generated from the plugin's declaration, argument checks and tool metadata."""
from pathlib import Path
import sys
import unittest

from jsonschema import Draft202012Validator, ValidationError

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/mcp'))
import lab_api_ops
import server

TOKEN = '12345678-1234-4234-8234-123456789abc'


class Available:
    def __init__(self, operations):
        self.operations = operations

    def available(self):
        return self.operations


class LabApiOps(unittest.TestCase):
    def test_every_declared_operation_is_a_tool(self):
        self.assertTrue({'ui_list', 'ui_state', 'ui_click', 'tool_select', 'state_world', 'state_session', 'state_digest',
                         'state_tool', 'api_describe'} <= lab_api_ops.NAMES)
        tools = {tool.name: tool for tool in server.tools_for(Available(lab_api_ops.NAMES))}
        for name in lab_api_ops.NAMES:
            self.assertIn(name, server.OPS)
            self.assertIn('game_' + name, tools)
            tool = tools['game_' + name]
            self.assertTrue(tool.description)
            Draft202012Validator.check_schema(tool.inputSchema)
            self.assertEqual(tool.annotations.readOnlyHint, name in lab_api_ops.READS, name)
            self.assertEqual(tool.annotations.destructiveHint, name in lab_api_ops.ACTIONS, name)

    def test_actions_are_the_presses(self):
        self.assertEqual(lab_api_ops.ACTIONS, {'ui_click', 'tool_select'})

    def test_no_operation_takes_a_pixel(self):
        for name, schema in lab_api_ops.SCHEMAS.items():
            self.assertFalse({'x', 'y', 'x2', 'y2'} & set(schema['properties']), name)

    def test_names_do_not_collide_with_other_operations(self):
        legacy = set(server.OPS) - lab_api_ops.NAMES
        self.assertFalse(legacy & lab_api_ops.NAMES)
        for name in lab_api_ops.NAMES:
            self.assertRegex(name, r'^[a-z_]+$')

    def test_checks_agree_with_the_json_schemas(self):
        cases = {
            'ui_click': [({'id': 'bar:Edit/tab:Buildings', 'token': TOKEN}, True),
                         ({'id': 'bar:Edit/tab:Buildings'}, False),
                         ({'id': 'a', 'token': 'stale'}, False),
                         ({'id': '', 'token': TOKEN}, False),
                         ({'id': 'a', 'token': TOKEN, 'x': 5}, False),
                         ({'id': 7, 'token': TOKEN}, False)],
            'tool_select': [({'family': 'Network', 'token': TOKEN}, True),
                            ({'family': 'Network', 'token': TOKEN, 'slot': 0}, True),
                            ({'family': 'Network', 'token': TOKEN, 'slot': 255}, True),
                            ({'family': 'Network', 'token': TOKEN, 'slot': 256}, False),
                            ({'family': 'Network', 'token': TOKEN, 'slot': True}, False),
                            ({'family': 'NPCs', 'token': TOKEN}, True),
                            ({'family': 5, 'token': TOKEN}, False)],
            'ui_list': [({}, True), ({'bar': 'Edit', 'visible_only': True}, True), ({'visible_only': 'yes'}, False), ({'bar': ''}, False)],
            'ui_raw': [({'id': 'a'}, True), ({'id': 'a', 'bytes': 16}, True), ({'id': 'a', 'bytes': 15}, False), ({'id': 'a', 'bytes': 1025}, False)],
            'state_world': [({}, True), ({'id': 'a'}, False)],
        }
        for op, entries in cases.items():
            validator = Draft202012Validator(lab_api_ops.SCHEMAS[op])
            for arguments, valid in entries:
                try:
                    validator.validate(arguments)
                    schema_valid = True
                except ValidationError:
                    schema_valid = False
                try:
                    lab_api_ops.validate(op, arguments)
                    check_valid = True
                except ValueError:
                    check_valid = False
                self.assertEqual(schema_valid, valid, f'schema {op} {arguments}')
                self.assertEqual(check_valid, valid, f'check {op} {arguments}')

    def test_validate_names_the_violated_rule(self):
        with self.assertRaisesRegex(ValueError, 'requires token'):
            lab_api_ops.validate('ui_click', {'id': 'a'})
        with self.assertRaisesRegex(ValueError, 'no argument x'):
            lab_api_ops.validate('ui_click', {'id': 'a', 'token': TOKEN, 'x': 1})
        with self.assertRaisesRegex(ValueError, 'object'):
            lab_api_ops.validate('ui_list', [])
        with self.assertRaisesRegex(ValueError, 'not a lab API operation'):
            lab_api_ops.validate('native_pointer', {})

    def test_dispatch_rejects_bad_arguments_before_the_mailbox(self):
        class Unbound:
            def request(self, op, args):
                raise AssertionError('the mailbox must not be reached')

        with self.assertRaises(server.RuntimeErrorDetail) as caught:
            server.dispatch(Unbound(), 'game_ui_click', {'id': 'a'})
        self.assertEqual(caught.exception.code, 'invalid_args')

    def test_dispatch_forwards_valid_arguments(self):
        class Recorder:
            def __init__(self):
                self.calls = []

            def request(self, op, args):
                self.calls.append((op, args))
                return {'ok': True}

        recorder = Recorder()
        server.dispatch(recorder, 'game_state_world', {})
        server.dispatch(recorder, 'game_tool_select', {'family': 'Buildings', 'token': TOKEN})
        self.assertEqual(recorder.calls, [('state_world', {}), ('tool_select', {'family': 'Buildings', 'token': TOKEN})])


if __name__ == '__main__':
    unittest.main()
