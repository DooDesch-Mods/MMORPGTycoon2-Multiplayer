"""Run a chain of lab blocks on the running two-instance lab and write a result file.

Usage:
  python -X utf8 tools/e2e/chain.py tools/e2e/chains/core_path.json [--run-id ID] [--set name=value ...]
  python -X utf8 tools/e2e/chain.py --list

The lab must already run (tools/framework_local_test.py). Without --run-id the
runner takes the run from _MPTest/fl/run.json. The result file is
artifacts/chains/<chain>-<UTC>/result.json; MCP and Framework evidence of every
step lands in the acceptance folder it names.
"""
import argparse
import json
import sys
import time
import traceback
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'tools/mcp'))
sys.path.insert(0, str(Path(__file__).resolve().parent))

from local_acceptance import AcceptanceError, AcceptanceRunner, write_json  # noqa: E402
from lab_blocks import BlockError, Context, describe, run_step  # noqa: E402
import lab_api_blocks  # noqa: E402,F401  (registers the typed lab API blocks)


def parse_value(text):
    try:
        return json.loads(text)
    except json.JSONDecodeError:
        return text


def load_steps(path, seen=()):
    """Read a chain file; a step {"include": "other.json"} inserts that chain's steps (path relative to this file)."""
    path = path.resolve()
    if path in seen:
        raise ValueError(f'chain include cycle at {path}')
    steps = []
    for step in json.loads(path.read_text(encoding='utf-8'))['steps']:
        if 'include' in step:
            steps.extend(load_steps(path.parent / step['include'], (*seen, path)))
        else:
            steps.append(step)
    return steps


def load_defaults(path, seen=()):
    """Variable defaults of a chain file and its includes; the including file wins over what it includes."""
    path = path.resolve()
    if path in seen:
        raise ValueError(f'chain include cycle at {path}')
    chain = json.loads(path.read_text(encoding='utf-8'))
    defaults = {}
    for step in chain['steps']:
        if 'include' in step:
            defaults.update(load_defaults(path.parent / step['include'], (*seen, path)))
    defaults.update(chain.get('defaults', {}))
    return defaults


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('chain', nargs='?', type=Path)
    parser.add_argument('--list', action='store_true', help='print every block with its parameters')
    parser.add_argument('--test-root', type=Path, default=ROOT / '_MPTest/fl')
    parser.add_argument('--run-id')
    parser.add_argument('--set', action='append', default=[], metavar='NAME=VALUE', help='preset a chain variable')
    parser.add_argument('--wait-seconds', type=float, default=60, help='bound of one Framework request')
    args = parser.parse_args(argv)
    if args.list:
        print(describe())
        return 0
    if not args.chain:
        parser.error('a chain file is required')
    chain = json.loads(args.chain.read_text(encoding='utf-8'))
    chain['steps'] = load_steps(args.chain)
    manifest = json.loads((args.test_root / 'run.json').read_text(encoding='utf-8'))
    run_id = args.run_id or manifest['run_id']
    started = datetime.now(timezone.utc)
    directory = ROOT / 'artifacts/chains' / f'{args.chain.stem}-{started:%Y%m%dT%H%M%SZ}'
    directory.mkdir(parents=True, exist_ok=False)
    result_path = directory / 'result.json'
    runner_args = argparse.Namespace(test_root=args.test_root / 'runs' / run_id, expected_run_id=run_id, players=manifest['players'],
                                     cleanup=False, step_timeout=45, ready_timeout=60,
                                     wait_seconds=args.wait_seconds, candidate_binary=None)
    runner = AcceptanceRunner(runner_args, workspace=ROOT)
    result = {'chain': str(args.chain), 'name': chain.get('name', args.chain.stem), 'run_id': run_id,
              'started_utc': started.isoformat(), 'acceptance_dir': str(runner.directory), 'state': 'running', 'steps': []}
    write_json(result_path, result)
    print(f'chain {result["name"]} run={run_id} result={result_path}')
    try:
        runner.load_manifests()
    except AcceptanceError as error:
        result.update(state='failed', error=f'lab manifests: {error}')
        write_json(result_path, result)
        print('FAILED', result['error'])
        return 1
    context = Context(runner)
    # A chain names its own defaults; --set overrides them.
    context.vars.update(load_defaults(args.chain))
    for setting in args.set:
        key, _, value = setting.partition('=')
        context.vars[key] = parse_value(value)
    for index, step in enumerate(chain['steps'], 1):
        record = {'index': index, 'step': step, 'state': 'running'}
        result['steps'].append(record)
        write_json(result_path, result)
        began = time.monotonic()
        label = step.get('name', step.get('block'))
        try:
            record['evidence'] = run_step(context, step)
            record['state'] = 'passed'
            print(f'  {index:02d} {label} passed ({time.monotonic() - began:.1f}s)')
        except (BlockError, AcceptanceError) as error:
            record.update(state='failed', error=str(error))
            print(f'  {index:02d} {label} FAILED: {error}')
        except Exception as error:  # an unexpected fault ends the chain with its traceback in the result
            record.update(state='failed', error=f'{type(error).__name__}: {error}', traceback=traceback.format_exc())
            print(f'  {index:02d} {label} FAILED with {type(error).__name__}: {error}')
        record['seconds'] = round(time.monotonic() - began, 1)
        write_json(result_path, result)
        if record['state'] == 'failed':
            break
    result['vars'] = {key: value for key, value in context.vars.items() if isinstance(value, (str, int, float, bool))}
    result['state'] = 'passed' if all(item['state'] == 'passed' for item in result['steps']) and \
        len(result['steps']) == len(chain['steps']) else 'failed'
    result['finished_utc'] = datetime.now(timezone.utc).isoformat()
    write_json(result_path, result)
    runner.summary['state'] = result['state']
    runner.persist()
    print(f'chain {result["state"]}: {result_path}')
    return 0 if result['state'] == 'passed' else 1


if __name__ == '__main__':
    sys.exit(main())
