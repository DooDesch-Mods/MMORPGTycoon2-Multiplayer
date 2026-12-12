"""Typed lab API operations: UI addressing by element and typed game-state reads.

The operations are declared once in the plugin (src/lab/op_specs.cpp). `test_lab_api --dump` writes that
declaration to lab_api_ops.json, and this module builds the MCP tool schemas and the argument checks from it,
so the plugin and the server cannot drift apart: the C++ test fails while the file is stale.
"""
import json
import re
from pathlib import Path

SOURCE = Path(__file__).with_name('lab_api_ops.json')
UUID = r'[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}'
# Mailbox request names equal the plugin's operation names.
SPEC = json.loads(SOURCE.read_text(encoding='utf-8'))
OPS = {op['name']: op for op in SPEC['ops']}
NAMES = set(OPS)
READS = {name for name, op in OPS.items() if op['kind'] == 'read'}
ACTIONS = NAMES - READS
DESCRIPTIONS = {name: op['doc'] for name, op in OPS.items()}


def _property(field):
    kind = field['type']
    if kind == 'string':
        result = {'type': 'string', 'description': field['doc']}
        if field.get('values'):
            result['enum'] = list(field['values'])
        else:
            result.update(minLength=1, maxLength=256)
        if field['name'] == 'token':
            result['pattern'] = '^' + UUID + '$'
        return result
    if kind == 'integer':
        return {'type': 'integer', 'description': field['doc'], 'minimum': field['min'], 'maximum': field['max']}
    return {'type': 'boolean', 'description': field['doc']}


SCHEMAS = {
    name: {'type': 'object', 'properties': {field['name']: _property(field) for field in op['fields']},
           'required': [field['name'] for field in op['fields'] if field['required']], 'additionalProperties': False}
    for name, op in OPS.items()
}


def validate(op, arguments):
    """Check the arguments of one operation; raises ValueError with the first violated rule."""
    spec = OPS.get(op)
    if spec is None:
        raise ValueError(f'{op} is not a lab API operation')
    if not isinstance(arguments, dict):
        raise ValueError(f'{op} requires an object as arguments')
    fields = {field['name']: field for field in spec['fields']}
    for key in arguments:
        if key not in fields:
            raise ValueError(f'{op} has no argument {key}')
    for name, field in fields.items():
        if name not in arguments:
            if field['required']:
                raise ValueError(f'{op} requires {name}')
            continue
        value = arguments[name]
        if field['type'] == 'string':
            if not isinstance(value, str):
                raise ValueError(f'{op} {name} requires a string')
            if field.get('values'):
                if value not in field['values']:
                    raise ValueError(f'{op} {name} has no value {value}')
            elif not 1 <= len(value) <= 256:
                raise ValueError(f'{op} {name} requires 1 through 256 characters')
            if name == 'token' and re.fullmatch(UUID, value) is None:
                raise ValueError(f'{op} token requires a canonical lowercase UUID')
        elif field['type'] == 'integer':
            if type(value) is not int:
                raise ValueError(f'{op} {name} requires an integer')
            if not field['min'] <= value <= field['max']:
                raise ValueError(f'{op} {name} requires {field["min"]} through {field["max"]}')
        elif type(value) is not bool:
            raise ValueError(f'{op} {name} requires a boolean')
