"""Entry point table: reads the Framework's multiplayer catalog and checks src/game/entry_points.json.

Every plugin route of the catalog (names starting with "mp.") and every tool class of the game has exactly
one class in the table. The class says what the original entry point does on a peer. It never blocks a player.

    python tools/entry_table.py [--sdk DIR] [--rtti MT2.exe]    check the table, exit 1 on a problem
    python tools/entry_table.py --missing [--sdk DIR]           list catalog routes without a class
"""
import argparse
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / "src" / "game" / "entry_points.json"
CATALOG = Path("adapters") / "mt2" / "multiplayer-catalog.json"
SDK_CANDIDATES = (Path(".ci-deps") / "framework", Path("build") / "framework-sdk")
SHARED = "shared_world"
CLASSES = (SHARED, "local_only", "presentation_only")
PREVIEW_IDS = ("redirected", "none_found", "unverified")
BASES = ("name",)
PLUGIN_PREFIX = "mp."
TOOL_PREFIX = "mmoCursorBehaviour"
# Itanium type_info name of a plain class: its length in decimal followed by the name, then the terminator.
TOOL_RTTI = re.compile(rb"(?<![A-Za-z0-9_])(\d{1,3})(" + TOOL_PREFIX.encode() + rb"[A-Za-z0-9_]+)\x00")
ACTION_ENUM = ROOT / "src" / "game" / "typed_action" / "action_session.h"


class TableError(Exception):
    pass


def find_sdk(explicit=None):
    """The Framework SDK that provides the catalog: --sdk, MT2_FRAMEWORK_SDK, then the documented clone folders."""
    candidates = [Path(explicit)] if explicit else []
    if os.environ.get("MT2_FRAMEWORK_SDK"):
        candidates.append(Path(os.environ["MT2_FRAMEWORK_SDK"]))
    candidates.extend(ROOT / path for path in SDK_CANDIDATES)
    for path in candidates:
        if (path / CATALOG).is_file():
            return path
    raise TableError("Framework SDK with adapters/mt2/multiplayer-catalog.json not found; clone the pinned tag to "
                     "build/framework-sdk or set MT2_FRAMEWORK_SDK. Tried: " + ", ".join(str(path) for path in candidates))


def load_catalog(sdk):
    """Plugin routes of the catalog as {route name: feature}. Framework routes are not part of the table."""
    data = json.loads((Path(sdk) / CATALOG).read_text(encoding="utf-8"))
    routes = {}
    for target in data["targets"]:
        name = target["name"]
        if not name.startswith(PLUGIN_PREFIX):
            continue
        if len(target["groups"]) != 1:
            raise TableError(f"{name}: expected one feature group, found {len(target['groups'])}")
        routes[name] = target["groups"][0]["feature"]
    return routes


def load_table(path=TABLE):
    return json.loads(Path(path).read_text(encoding="utf-8"))


def record_of(table, name, feature):
    """The record of one catalog route: its own entry first, then the record of its feature family."""
    return table["entries"].get(name) or table["families"].get(feature)


def class_of(table, name, feature):
    record = record_of(table, name, feature)
    return record["class"] if record else None


def check_record(label, record, needs_ids):
    problems = []
    if record.get("class") not in CLASSES:
        problems.append(f"{label}: class {record.get('class')!r} is not one of {', '.join(CLASSES)}")
    if "basis" in record and record["basis"] not in BASES:
        problems.append(f"{label}: basis {record['basis']!r} is not one of {', '.join(BASES)}")
    ids = record.get("preview_ids")
    if ids is not None and ids not in PREVIEW_IDS:
        problems.append(f"{label}: preview_ids {ids!r} is not one of {', '.join(PREVIEW_IDS)}")
    if needs_ids and ids is None:
        problems.append(f"{label}: {record.get('class')} needs preview_ids")
    return problems


def check_routes(table, routes):
    """Problems of the families and entries against the catalog; empty when every route has exactly one class."""
    problems = []
    for name, record in table["families"].items():
        problems += check_record(f"family {name!r}", record, record.get("class") != SHARED)
    for name, record in table["entries"].items():
        problems += check_record(f"entry {name}", record, record.get("class") != SHARED)
    for name, feature in sorted(routes.items()):
        if record_of(table, name, feature) is None:
            problems.append(f"catalog route {name} (feature {feature!r}) has no class")
    for feature in sorted(set(table["families"]) - set(routes.values())):
        problems.append(f"family {feature!r} is not in the catalog any more")
    for name in sorted(set(table["entries"]) - set(routes)):
        problems.append(f"entry {name} is not in the catalog any more")
    for name, record in sorted(table["entries"].items()):
        family = table["families"].get(routes.get(name))
        if family and family.get("class") == record.get("class") and family.get("preview_ids") == record.get("preview_ids"):
            problems.append(f"entry {name} repeats its family; drop the entry")
    return problems


def check_tools(table, listed=None):
    """Problems of the tool section; `listed` is the tool class set of the game executable when it is available."""
    problems = []
    tools = table["tools"]
    if table["tool_class_count"] != len(tools):
        problems.append(f"tool_class_count is {table['tool_class_count']} but {len(tools)} tool classes are listed")
    known = action_names()
    for name, record in sorted(tools.items()):
        if not name.startswith(TOOL_PREFIX):
            problems.append(f"tool {name} is not a {TOOL_PREFIX} class")
        problems += check_record(f"tool {name}", record, True)
        if record.get("actions") and record.get("class") != SHARED:
            problems.append(f"tool {name} names actions but is not {SHARED}")
        for action in record.get("actions", []):
            if action not in known:
                problems.append(f"tool {name} names unknown action {action}")
    if listed is not None:
        for name in sorted(set(listed) - set(tools)):
            problems.append(f"tool class {name} exists in the game but has no class")
        for name in sorted(set(tools) - set(listed)):
            problems.append(f"tool class {name} is in the table but not in the game")
    return problems


def action_names():
    text = ACTION_ENUM.read_text(encoding="utf-8")
    body = re.search(r"enum class Action\b[^{]*\{(.*?)\};", text, re.S)
    if not body:
        raise TableError(f"enum class Action not found in {ACTION_ENUM}")
    return set(re.findall(r"\b([A-Z][A-Za-z0-9]+)\b", body.group(1)))


def rtti_tool_classes(exe):
    """Tool classes of the game executable: type_info names of the mmoCursorBehaviour subclasses (not the base)."""
    names = set()
    for length, name in TOOL_RTTI.findall(Path(exe).read_bytes()):
        if int(length) == len(name):
            names.add(name.decode("ascii"))
    return sorted(names)


def summary(table, routes):
    counts = {kind: 0 for kind in CLASSES}
    for name, feature in routes.items():
        kind = class_of(table, name, feature)
        if kind in counts:
            counts[kind] += 1
    tools = {kind: sum(1 for record in table["tools"].values() if record.get("class") == kind) for kind in CLASSES}
    return f"{len(routes)} routes {counts}; {len(table['tools'])} tool classes {tools}"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sdk", help="Framework SDK folder")
    parser.add_argument("--rtti", help="game executable whose tool classes are compared with the table")
    parser.add_argument("--missing", action="store_true", help="print catalog routes without a class and exit")
    args = parser.parse_args(argv)
    table = load_table()
    try:
        routes = load_catalog(find_sdk(args.sdk))
        if args.missing:
            for name, feature in sorted(routes.items()):
                if record_of(table, name, feature) is None:
                    print(f"{name}\t{feature}")
            return 0
        problems = check_routes(table, routes) + check_tools(table, rtti_tool_classes(args.rtti) if args.rtti else None)
    except TableError as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    for problem in problems:
        print(f"error: {problem}", file=sys.stderr)
    print(summary(table, routes) + f"; {len(problems)} problems")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
