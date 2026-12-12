"""The ordered GameUpdate branch must keep the per-frame ticks that have no ordered step.

game_update_after returns early once an ordered session is selected, before the old per-mode
ticks run. Every co-op session is ordered, so a tick that only sits behind that return never
runs in co-op: the cursor markers stayed silent this way. These ticks must run inside the
ordered branch, after ordered_startup::started().
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DLL_MAIN = ROOT / 'src' / 'core' / 'dll_main.cpp'
ORDERED_TICKS = ('game::coop_cursor::production::tick()', 'game::native_free_diagnostics::drain_logs()')


def block(text, start):
    """Returns the brace block that opens at or after start."""
    opening = text.index('{', start)
    depth = 0
    for index in range(opening, len(text)):
        if text[index] == '{':
            depth += 1
        elif text[index] == '}':
            depth -= 1
            if not depth:
                return text[opening:index + 1]
    raise AssertionError('unbalanced braces after offset %d' % start)


def ordered_branch():
    text = DLL_MAIN.read_text(encoding='utf-8', errors='replace')
    function = re.search(r'static void game_update_after\s*\(', text)
    if not function:
        raise AssertionError('game_update_after not found in src/core/dll_main.cpp')
    body = block(text, function.end())
    branch = re.search(r'if\s*\(\s*game::ordered_startup::selected\(\)\s*\)\s*\{', body)
    if not branch:
        raise AssertionError('ordered branch of game_update_after not found')
    return block(body, branch.start())


class OrderedFrameTicks(unittest.TestCase):
    def test_ordered_branch_runs_ticks_after_start(self):
        branch = ordered_branch()
        started = re.search(r'if\s*\(\s*game::ordered_startup::started\(\)\s*\)\s*\{', branch)
        self.assertIsNotNone(started, 'ordered branch lacks its started() block')
        started_block = block(branch, started.start())
        for tick in ORDERED_TICKS:
            self.assertIn(tick, started_block, f'{tick} must run in the ordered branch once the session started')


if __name__ == '__main__':
    unittest.main()
