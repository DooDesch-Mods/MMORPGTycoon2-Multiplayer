"""Coverage test of the entry point table: every catalog route and every tool class has exactly one class."""
import copy
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import entry_table as et  # noqa: E402

EXPECTED_TOOL_CLASSES = 42


class EntryTableCoverage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.table = et.load_table()
        cls.routes = et.load_catalog(et.find_sdk())

    def test_every_catalog_route_has_a_class(self):
        self.assertGreater(len(self.routes), 0)
        self.assertEqual([], et.check_routes(self.table, self.routes))

    def test_every_tool_class_has_a_class(self):
        self.assertEqual(EXPECTED_TOOL_CLASSES, len(self.table["tools"]))
        self.assertEqual([], et.check_tools(self.table))

    def test_framework_routes_are_not_in_the_table(self):
        self.assertTrue(all(name.startswith(et.PLUGIN_PREFIX) for name in self.routes))
        self.assertTrue(all(name.startswith(et.PLUGIN_PREFIX) for name in self.table["entries"]))

    def test_a_new_catalog_route_fails(self):
        routes = dict(self.routes, **{"mp.new-feature.deadbeef": "A feature the table does not know"})
        problems = et.check_routes(self.table, routes)
        self.assertEqual(1, len(problems))
        self.assertIn("mp.new-feature.deadbeef", problems[0])

    def test_a_dropped_family_fails(self):
        table = copy.deepcopy(self.table)
        feature = next(iter(table["families"]))
        del table["families"][feature]
        problems = et.check_routes(table, self.routes)
        self.assertTrue(problems)
        self.assertTrue(all("has no class" in problem for problem in problems))

    def test_a_removed_catalog_route_fails(self):
        table = copy.deepcopy(self.table)
        table["entries"]["mp.removed-route.00000"] = {"class": "local_only", "preview_ids": "none_found"}
        problems = et.check_routes(table, self.routes)
        self.assertEqual(1, len(problems))
        self.assertIn("not in the catalog any more", problems[0])

    def test_an_unknown_class_fails(self):
        table = copy.deepcopy(self.table)
        feature = next(iter(table["families"]))
        table["families"][feature]["class"] = "mostly_shared"
        self.assertTrue(any("mostly_shared" in problem for problem in et.check_routes(table, self.routes)))

    def test_a_non_shared_class_needs_preview_ids(self):
        table = copy.deepcopy(self.table)
        feature = next(iter(table["families"]))
        table["families"][feature] = {"class": "local_only"}
        self.assertTrue(any("needs preview_ids" in problem for problem in et.check_routes(table, self.routes)))

    def test_a_missing_tool_class_fails(self):
        listed = sorted(self.table["tools"]) + ["mmoCursorBehaviourBrandNew"]
        problems = et.check_tools(self.table, listed)
        self.assertEqual(1, len(problems))
        self.assertIn("mmoCursorBehaviourBrandNew", problems[0])

    def test_a_tool_that_left_the_game_fails(self):
        listed = sorted(self.table["tools"])[1:]
        self.assertEqual(1, len(et.check_tools(self.table, listed)))

    def test_a_tool_with_an_unknown_action_fails(self):
        table = copy.deepcopy(self.table)
        table["tools"]["mmoCursorBehaviourBuild"]["actions"] = ["NoSuchAction"]
        self.assertTrue(any("NoSuchAction" in problem for problem in et.check_tools(table)))

    def test_rtti_name_reader_takes_subclasses_only(self):
        import tempfile
        blob = b"\x00" + b"18mmoCursorBehaviour\x00" + b"23mmoCursorBehaviourBuild\x00" + b"9mmoCursorBehaviourBuild\x00"
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "game.bin"
            exe.write_bytes(blob)
            self.assertEqual(["mmoCursorBehaviourBuild"], et.rtti_tool_classes(exe))


if __name__ == "__main__":
    unittest.main()
