"""Source check: test hooks use lab::unlocked(), and local_test stays the loopback transport choice.

Every file below may name local_test only as often as listed, because there it selects the relay
transport, the lobby source or the local session. A new test hook that checks local_test instead of
mt2mp::lab::unlocked() raises a count or adds a file and fails here.
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
TRANSPORT = {
    'include/mt2mp/core/config.h': 2,
    'include/mt2mp/core/framework_open_paths.h': 5,
    'include/mt2mp/core/framework_profile.h': 1,
    'src/core/dll_main.cpp': 4,
    'src/core/framework_plugin.cpp': 1,
    'src/core/framework_profile.cpp': 2,
    'src/core/reporting_session.cpp': 1,
    'src/game/coop_cursor/production.cpp': 1,
    'src/game/framework_lobby_domain.inc': 13,
    'src/game/framework_ordered_lobby.inc': 1,
    'src/game/lobby_progress.cpp': 2,
    'src/game/native_lobby_framework.inc': 16,
    'src/game/ordered_startup.h': 3,
    'src/game/session_provider.cpp': 1,
    'src/game/session_reload/production.cpp': 1,
    'src/game/typed_action/sidecar_adapter.cpp': 2,
    'src/game/typed_action/steam_action_adapter.cpp': 1,
    'src/game/typed_action_runtime.cpp': 1,
    'src/game/ui_remove_runtime.cpp': 1,
    'src/net/local_session.cpp': 2,
    'src/net/session_wire.cpp': 1,
    'src/net/sidecar_client.cpp': 1,
}
SOURCES = ('.cpp', '.h', '.hpp', '.inc')
WORD = re.compile(r'\blocal_test\b')


def sources():
    for base in ('src', 'include'):
        for path in sorted((ROOT / base).rglob('*')):
            if path.is_file() and path.suffix in SOURCES:
                yield path.relative_to(ROOT).as_posix(), path.read_text(encoding='utf-8', errors='replace')


class LabGateSourceTests(unittest.TestCase):
    def test_local_test_only_selects_the_transport(self):
        found = {}
        for relative, text in sources():
            count = len(WORD.findall(text))
            if count:
                found[relative] = count
        extra = {path: count for path, count in found.items() if count > TRANSPORT.get(path, 0)}
        self.assertEqual(extra, {}, 'test hooks must check mt2mp::lab::unlocked(), not local_test '
                         '(file: uses found; allowed transport uses are listed in this test)')

    def test_no_diagnostics_compile_switch(self):
        paths = [ROOT / 'cmake/framework_plugin.cmake', ROOT / 'tools/build.py']
        paths.extend(path for base in ('src', 'include') for path in (ROOT / base).rglob('*')
                     if path.is_file() and path.suffix in SOURCES)
        hits = [path.relative_to(ROOT).as_posix() for path in paths
                if 'MT2MP_DIAGNOSTICS' in path.read_text(encoding='utf-8', errors='replace')]
        self.assertEqual(hits, [], 'lab and players run one DLL; diagnostics unlock at runtime only')


if __name__ == '__main__':
    unittest.main()
