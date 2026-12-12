"""A preview-ID redirect switches the object_ids digest component to the shared count.

A redirect has to touch the native allocator or its counter. Source that does so must also
call the marker, so object_ids counts only the IDs that ordered ticks took.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ALLOCATOR = re.compile(r"0x0*(4821c0|13d9fa0)\b", re.IGNORECASE)
# These files only read the counter or guard the allocator's code.
READERS = {"src/game/ability_edit_codes.h", "src/game/state_digest_native.h"}
MARKER = "mark_preview_id_redirect_installed("
DEFINITION = "src/game/typed_action/state_digest.h"
REDIRECT = "src/game/preview_id_redirect_native.h"
RUNTIME = "src/game/typed_action/ordered_runtime.h"


def unmarked_redirects(files):
    """Files that touch the allocator while no source calls the marker."""
    marked = any(MARKER in text for name, text in files.items() if name != DEFINITION)
    if marked:
        return []
    return sorted(name for name, text in files.items() if name not in READERS and ALLOCATOR.search(text))


def sources():
    return {path.relative_to(ROOT).as_posix(): path.read_text(encoding="utf-8", errors="replace")
            for folder in ("src", "include") for path in (ROOT / folder).rglob("*")
            if path.suffix in {".h", ".hpp", ".cpp", ".inc", ".asm"}}


class PreviewIdRedirectTest(unittest.TestCase):
    def test_allocator_users_call_the_marker(self):
        self.assertEqual(unmarked_redirects(sources()), [],
                         "call mark_preview_id_redirect_installed() where the redirect installs its hook")

    def test_scan_still_sees_the_marker_and_the_known_readers(self):
        files = sources()
        self.assertIn(MARKER, files[DEFINITION])
        for name in READERS:
            self.assertRegex(files[name], ALLOCATOR)

    def test_redirect_hooks_the_allocator_and_marks_only_after_enabling_it(self):
        text = sources()[REDIRECT]
        self.assertRegex(text, ALLOCATOR)
        self.assertIn(MARKER, text)
        self.assertGreater(text.index(MARKER), text.rindex("MH_EnableHook("),
                           "the digest may only switch to the shared count once the hooks are enabled")

    def test_redirect_routes_by_framework_tick_phase(self):
        text = sources()[REDIRECT]
        self.assertIn('"MT2FW_MT2_TickPhase"', text)
        self.assertIn("MT2FW_MT2_TICK_PHASE_SHARED", text)
        self.assertNotIn("object_ids reports only", text)
        self.assertIn("preview_id_redirect::phase_published(", sources()[RUNTIME])

    def test_every_ordered_session_installs_the_redirect(self):
        text = sources()[RUNTIME]
        self.assertIn("preview_id_redirect::install(", text)
        self.assertLess(text.index("preview_id_redirect::install("), text.index("preview_id_redirect::bind("))

    def test_unmarked_redirect_is_found(self):
        hook = {"src/game/preview_ids.cpp": "install(image+0x4821C0, &entry);", DEFINITION: MARKER}
        self.assertEqual(unmarked_redirects(hook), ["src/game/preview_ids.cpp"])

    def test_marked_redirect_passes(self):
        hook = {"src/game/preview_ids.cpp": "install(image+0x4821c0, &entry); " + MARKER + ");"}
        self.assertEqual(unmarked_redirects(hook), [])


if __name__ == "__main__":
    unittest.main()
