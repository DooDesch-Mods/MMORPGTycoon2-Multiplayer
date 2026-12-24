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
    'src/game/framework_lobby_domain.inc': 12,
    'src/game/lobby_progress.cpp': 4,
    'src/game/lobby_screen.h': 2,
    'src/game/lobby_snapshot.h': 1,
    'src/game/native_lobby_framework.inc': 11,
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


PRODUCTION_OPERATIONS = {'capture_local_snapshot', 'capture_recovery_snapshot', 'capture_resync_snapshot', 'capture_snapshot',
                         'load_snapshot', 'save_native'}
OPERATION_COMPARISON = re.compile(r'\b(?:operation|op)\s*==\s*"([a-z_]+)"|at\("op"\)\s*==\s*"([a-z_]+)"')


class MailboxGateTests(unittest.TestCase):
    """Every mailbox operation outside the production list sits behind mt2mp::lab::unlocked()."""

    def test_no_new_operation_compares_the_ungated_name(self):
        # Lab operations compare lab_operation (empty for a closed profile) or live in the lab API registry.
        text = (ROOT / 'src/core/dll_main.cpp').read_text(encoding='utf-8')
        found = {first or second for first, second in OPERATION_COMPARISON.findall(text)}
        self.assertEqual(found - PRODUCTION_OPERATIONS, set(),
                         'a mailbox operation compares the raw operation name; compare lab_operation or add it to the lab API')

    def test_lab_api_dispatch_checks_the_gate_before_any_handler(self):
        text = (ROOT / 'src/lab/api.cpp').read_text(encoding='utf-8')
        body = text[text.index('Outcome Registry::dispatch'):]
        self.assertIn('!gate_()', body)
        self.assertLess(body.index('!gate_()'), body.index('handler->second('),
                        'Registry::dispatch must test the gate before it calls a handler')
        self.assertEqual(len(re.findall(r'handler->second\(', text)), 1, 'a handler runs from Registry::dispatch only')

    def test_mailbox_reaches_the_lab_api_through_the_registry_only(self):
        text = (ROOT / 'src/core/dll_main.cpp').read_text(encoding='utf-8')
        self.assertEqual(len(re.findall(r'game_registry\(\)\.dispatch\(', text)), 1)
        self.assertIn('lab::api::game_registry().is_read(', text)
        self.assertIn('result["capabilities"][spec.name]=lab::unlocked()', text,
                      'the capabilities of the lab API report through the gate')

    def test_every_declared_operation_has_one_handler(self):
        specs = set(re.findall(r'^\s*\{"([a-z_]+)",Kind::', (ROOT / 'src/lab/op_specs.cpp').read_text(encoding='utf-8'), re.M))
        ops = (ROOT / 'src/lab/ops.cpp').read_text(encoding='utf-8')
        table = ops[ops.index('const std::pair<const char*,Handler> handlers[]'):]
        table = table[:table.index('};')]
        bound = re.findall(r'\{"([a-z_]+)",[a-z_]+\}', table)
        self.assertEqual(sorted(bound), sorted(specs), 'declare an operation in op_specs.cpp and bind its handler in ops.cpp together')
        self.assertEqual(len(bound), len(set(bound)))

    def test_lab_api_stays_out_of_the_player_surface(self):
        # The registry is bound only by ops.cpp; no other source names the handler table or opens the gate itself.
        offenders = [relative for relative, text in sources()
                     if relative not in ('src/lab/api.cpp', 'include/mt2mp/lab/api.h', 'src/lab/ops.cpp', 'include/mt2mp/lab/ops.h')
                     and re.search(r'Registry::bind|\.bind\("', text) and 'lab::api' in text]
        self.assertEqual(offenders, [])


if __name__ == '__main__':
    unittest.main()
