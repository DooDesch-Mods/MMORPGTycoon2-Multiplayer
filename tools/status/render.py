#!/usr/bin/env python3
"""Build the co-op status outputs from status/coop-status.json.

Writes the generated blocks of README.md and listing/description.bbcode.txt and the status
graphic docs/images/coop-status.png. Text output needs only the standard library; the PNG
needs Pillow and is skipped with a warning when Pillow is missing.

  python -X utf8 tools/status/render.py           write all outputs
  python -X utf8 tools/status/render.py --check   fail on stale output or a header mismatch
  python -X utf8 tools/status/render.py --nexus   print Summary and Description, paste-ready
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
STATUS = ROOT / "status/coop-status.json"
README = ROOT / "README.md"
BBCODE = ROOT / "listing/description.bbcode.txt"
SUMMARY = ROOT / "listing/summary.txt"
PNG = ROOT / "docs/images/coop-status.png"
TEMPLATE = ROOT / "tools/packaging/README.template.md"

REPO_URL = "https://github.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer"
RAW_PNG_URL = "https://raw.githubusercontent.com/DooDesch-Mods/MMORPGTycoon2-Multiplayer/main/docs/images/coop-status.png"
NEXUS_MULTIPLAYER = "https://www.nexusmods.com/mmorpgtycoon2/mods/28"
NEXUS_FRAMEWORK = "https://www.nexusmods.com/mmorpgtycoon2/mods/25"
NEXUS_VORTEX = "https://www.nexusmods.com/site/mods/2465"
VORTEX_STAGING = "https://github.com/DooDesch-Mods/MMORPGTycoon2-Vortex#symbolic-links-are-not-allowed"
DISCORD = "https://mods.doodesch.de"

PNG_KEY = "coop-status-input"
WIDTH, HEIGHT = 1600, 900

# Player label per computed status, in display order: key, label, colour, README marker, meaning.
LABELS = [
    ("works", "Works", "#2E9E5B", "🟩", "Checked in game with two players on the current game build."),
    ("retest", "Needs retest", "#2A9D8F", "🟦", "Worked with two players in an earlier beta, before the game update."),
    ("partly", "Partly works", "#E0A800", "🟨", "Some parts work, others are limited or await reports (the note says which)."),
    ("untested", "Awaiting reports", "#E07B00", "🟧", "The mod shares it. No two players have confirmed it so far."),
    ("not_yet", "Not in co-op yet", "#C0392B", "🟥", "The mod does not share it."),
    ("bug", "Known bug", "#C0392B", "⚠️", "Meant to be shared, but fails."),
    ("unknown", "Unknown", "#8A8F98", "⬜", "Not known yet."),
]
LABEL = {k: (label, colour, mark, meaning) for k, label, colour, mark, meaning in LABELS}
INTERNAL = {"confirmed", "partial", "implemented_untested", "not_shared", "broken", "unknown"}
FROM_INTERNAL = {"partial": "partly", "implemented_untested": "untested", "not_shared": "not_yet",
                 "broken": "bug", "unknown": "unknown"}
RISK_TEXT = "Avoid in co-op for now: can block leaving the session (found in code, not seen in game)."
PRIORITY_TITLES = {1: "Most needed", 2: "Next", 3: "Also useful"}


class StatusError(Exception):
    pass


# ---------------------------------------------------------------- data

def load_status(path=STATUS):
    doc = json.loads(path.read_text(encoding="utf-8"))
    errors = validate(doc)
    if errors:
        raise StatusError("status file invalid:\n  " + "\n  ".join(errors))
    return doc


def validate(doc):
    """The checks of status/coop-status.schema.json that matter for rendering."""
    errors = []
    for key in ("mod_version", "game_build", "framework_runtime", "vortex_min_version", "updated",
                "tested_setup", "groups", "features"):
        if key not in doc:
            errors.append(f"header field missing: {key}")
    if errors:
        return errors
    groups = [g["id"] for g in doc["groups"]]
    if len(set(groups)) != len(groups):
        errors.append("duplicate group id")
    seen = set()
    for f in doc["features"]:
        fid = f.get("id", "?")
        if fid in seen:
            errors.append(f"duplicate feature id: {fid}")
        seen.add(fid)
        if f.get("group") not in groups:
            errors.append(f"{fid}: unknown group {f.get('group')}")
        if f.get("internal_status") not in INTERNAL:
            errors.append(f"{fid}: bad internal_status {f.get('internal_status')}")
        note = f.get("note") or ""
        if not note or len(note) > 100:
            errors.append(f"{fid}: note must have 1-100 characters, has {len(note)}")
        if f.get("risk") not in (None, "may_stop_session"):
            errors.append(f"{fid}: bad risk {f.get('risk')}")
        if bool(f.get("risk")) != bool(f.get("risk_family")):
            errors.append(f"{fid}: risk and risk_family must be set together")
        if f.get("test_priority") not in (None, 1, 2, 3):
            errors.append(f"{fid}: bad test_priority {f.get('test_priority')}")
        last = f.get("last_checked")
        if f.get("internal_status") == "confirmed" and not last:
            errors.append(f"{fid}: confirmed needs last_checked")
        if last is not None and not all(k in last for k in ("mod_version", "game_build", "date", "evidence")):
            errors.append(f"{fid}: last_checked needs mod_version, game_build, date, evidence")
    text = json.dumps(doc, ensure_ascii=False)
    if re.search(r"[A-Za-z]:\\\\(Users|Projects)", text):
        errors.append("local path in status file")
    return errors


def player_status(feature, game_build):
    if feature["internal_status"] == "confirmed":
        return "works" if feature["last_checked"]["game_build"] == game_build else "retest"
    return FROM_INTERNAL[feature["internal_status"]]


def tally(features, game_build):
    counts = {k: 0 for k, *_ in LABELS}
    for f in features:
        counts[player_status(f, game_build)] += 1
    total = len(features)
    proven = (counts["works"] + 0.5 * counts["retest"] + 0.5 * counts["partly"]) / total
    built = (counts["works"] + counts["retest"] + counts["partly"] + counts["untested"]) / total
    return {"counts": counts, "total": total, "proven": proven, "built": built}


def pct(value):
    return int(value * 100 + 0.5)


def summarize(doc):
    build = doc["game_build"]
    by_group = []
    for g in doc["groups"]:
        members = [f for f in doc["features"] if f["group"] == g["id"]]
        by_group.append({"id": g["id"], "name": g["name"], **tally(members, build)})
    return {"all": tally(doc["features"], build), "groups": by_group}


def header_errors(doc, root=ROOT):
    errors = []
    manifest = json.loads((root / "mod.json").read_text(encoding="utf-8"))
    if manifest["version"] != doc["mod_version"]:
        errors.append(f"mod_version {doc['mod_version']} != mod.json version {manifest['version']}")
    tag = json.loads((root / ".github/framework-sdk.json").read_text(encoding="utf-8"))["tag"]
    if tag.lstrip("v") != doc["framework_runtime"]:
        errors.append(f"framework_runtime {doc['framework_runtime']} != Framework pin {tag}")
    changelog = (root / "CHANGELOG.md").read_text(encoding="utf-8")
    match = re.search(r"^## " + re.escape(doc["mod_version"]) + r"\s*$(.*?)(?=^## |\Z)", changelog, re.M | re.S)
    if not match:
        errors.append(f"CHANGELOG.md has no section for {doc['mod_version']}")
    elif doc["game_build"] not in match.group(1):
        errors.append(f"CHANGELOG.md section {doc['mod_version']} does not name game build {doc['game_build']}")
    return errors


def ordered(doc, keys, extra=None):
    """Features with a player status in keys, in group order."""
    build = doc["game_build"]
    order = {g["id"]: i for i, g in enumerate(doc["groups"])}
    rows = [f for f in doc["features"] if player_status(f, build) in keys and (extra is None or extra(f))]
    return sorted(rows, key=lambda f: order[f["group"]])


def risk_groups(doc):
    """Risky features grouped by area: [(group name, [feature names])]."""
    out = []
    for g in doc["groups"]:
        names = [f["name"] for f in doc["features"] if f["group"] == g["id"] and f["risk"]]
        if names:
            out.append((g["name"], names))
    return out


def risk_families(doc):
    """Each risk family once, in file order."""
    return list(dict.fromkeys(f["risk_family"] for f in doc["features"] if f["risk"]))


def tests(doc):
    rows = [f for f in doc["features"] if f["test_priority"]]
    return sorted(rows, key=lambda f: f["test_priority"])  # stable: keeps file order inside a priority


def release_url(doc):
    return f"{REPO_URL}/releases/tag/v{doc['mod_version']}"


def beta_name(version):
    m = re.search(r"beta\.(\d+)$", version)
    return f"Beta {m.group(1)}" if m else version


# ---------------------------------------------------------------- README

def md_feature(f, build, with_label=False):
    label = f" ({LABEL[player_status(f, build)][0]})" if with_label else ""
    return f"- **{f['name']}**{label} - {f['note']}"


def readme_summary(doc, s):
    build = doc["game_build"]
    a = s["all"]
    c = a["counts"]
    lines = [
        f"**Early beta: {pct(a['proven'])}% proven in co-op, {pct(a['built'])}% built.** "
        "Proven means two players saw it work in game; Needs retest and Partly works count half. "
        "Built means the mod shares it, seen working or not.",
        "",
        f"Multiplayer {doc['mod_version']} | game build {build} | Framework Runtime {doc['framework_runtime']} or newer | "
        f"[Release notes]({release_url(doc)})",
        "",
        f"![Co-op status of Multiplayer {doc['mod_version']}: {pct(a['proven'])}% proven in co-op, "
        f"{pct(a['built'])}% built, with one bar per area.](docs/images/coop-status.png)",
        "",
        "| Status | Features | Meaning |",
        "|---|---:|---|",
    ]
    for key, label, _colour, mark, meaning in LABELS:
        lines.append(f"| {mark} {label} | {c[key]} | {meaning} |")
    lines += ["", "## What works in co-op", ""]
    for key in ("works", "retest", "partly"):
        label, _colour, mark, meaning = LABEL[key]
        lines += [f"### {mark} {label}", "", meaning, ""]
        lines += [md_feature(f, build) for f in ordered(doc, {key})]
        lines.append("")

    lines += [
        "## Help us test",
        "",
        "Pick an item, try it with a friend and tell us what happened. Use **Report a problem** in the "
        f"Multiplayer window, then post the report number in the [Discord]({DISCORD}) with your Multiplayer "
        "version, Runtime version and game build.",
        "",
    ]
    listed = tests(doc)
    for prio, title in PRIORITY_TITLES.items():
        rows = [f for f in listed if f["test_priority"] == prio]
        if rows:
            lines += [f"**{title}**", ""] + [md_feature(f, build, True) for f in rows] + [""]
    listed_ids = {f["id"] for f in listed}
    more_untested = len([f for f in ordered(doc, {"untested"}) if f["id"] not in listed_ids and not f["risk"]])
    lines += [
        f"{more_untested} more features are shared and await reports, and {c['unknown']} are not known yet. "
        "The [full list](#all-features) has them all.",
        "",
    ]
    risky = risk_groups(doc)
    if risky or c["bug"] or c["not_yet"]:
        lines += ["## Not in co-op yet", ""]
    if risky:
        lines += ["> [!WARNING]", f"> **{RISK_TEXT}** These features are listed only here.", ">"]
        lines += [f"> - **{group}:** {'; '.join(names)}" for group, names in risky]
        lines.append("")
    for key in ("bug", "not_yet"):
        rows = ordered(doc, {key}, lambda f: not f["risk"])
        if rows:
            label, _colour, mark, _meaning = LABEL[key]
            lines += [f"### {mark} {label}", ""] + [md_feature(f, build) for f in rows] + [""]
    return "\n".join(lines).rstrip() + "\n"


def readme_install(doc):
    return "\n".join([
        f"Needs MMORPG Tycoon 2 game build {doc['game_build']} on Steam (Windows x64), Vortex "
        f"{doc['vortex_min_version']} or later and MT2 Mod Framework Runtime {doc['framework_runtime']} or newer. "
        "Every player needs the same Multiplayer and Runtime version.",
        "",
        f"1. Install the **MMORPG Tycoon 2 Vortex Extension** ({NEXUS_VORTEX}) and restart Vortex.",
        "2. Install the **Framework Runtime** `MT2Framework-<version>-windows-x64.zip` from "
        f"{NEXUS_FRAMEWORK} (not the SDK ZIP).",
        f"3. Install the Multiplayer ZIP from {NEXUS_MULTIPLAYER}, enable it and deploy.",
        "4. Start the game through Steam.",
        "",
        "If mods show 'Symbolic links are not allowed', move the Vortex Mod Staging Folder to the game's drive "
        f"and set Deployment Method to Hardlink Deployment. [Details in the Vortex Extension README]({VORTEX_STAGING}).",
    ]) + "\n"


def readme_table(doc, s):
    build = doc["game_build"]
    lines = [
        "<details>",
        f"<summary>Show all {s['all']['total']} features by area</summary>",
        "",
    ]
    for g in s["groups"]:
        lines += [
            f"### {g['name']}",
            "",
            f"{pct(g['proven'])}% proven, {pct(g['built'])}% built.",
            "",
            "| Feature | Status | Note | Last two-player check |",
            "|---|---|---|---|",
        ]
        for f in doc["features"]:
            if f["group"] != g["id"]:
                continue
            label, _colour, mark, _meaning = LABEL[player_status(f, build)]
            status = f"{mark} {label}" + (", ⛔ avoid for now" if f["risk"] else "")
            last = f["last_checked"]
            checked = f"{beta_name(last['mod_version'])}, game build {last['game_build']}" if last else "-"
            lines.append(f"| {f['name']} | {status} | {f['note']} | {checked} |")
        lines.append("")
    lines.append("</details>")
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- Nexus BBCode

def bb_escape(text):
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def bb_names(features, limit):
    names = [bb_escape(f["name"]) for f in features[:limit]]
    more = len(features) - len(names)
    return ", ".join(names) + (f" and {more} more" if more > 0 else "")


def bb_gate(doc):
    return (f"[b]Needs game build {doc['game_build']} and Framework Runtime {doc['framework_runtime']} or newer. "
            "Every player needs the same version.[/b]\n")


def bb_status(doc, s):
    a = s["all"]
    c = a["counts"]

    def head(key):
        label, colour, _mark, _meaning = LABEL[key]
        return f"[color={colour}][b]{label}[/b][/color]"

    lines = [
        f"[img]{RAW_PNG_URL}[/img]",
        f"[b]{pct(a['proven'])}% proven in co-op, {pct(a['built'])}% built.[/b] "
        "Proven means two players saw it work in game.",
        "[list]",
        f"[*]{head('works')}: {bb_names(ordered(doc, {'works'}), 6)}.",
        f"[*]{head('retest')}: {c['retest']} features that worked in an earlier beta.",
        f"[*]{head('partly')} {c['partly']}, {head('untested')} {c['untested']}, "
        f"{head('not_yet')} {c['not_yet'] + c['bug']}.",
        "[/list]",
        (f"[color=#C0392B][b]Avoid in co-op for now:[/b][/color] {bb_escape(', '.join(risk_families(doc)))}. "
         "They can block leaving the session (found in code, not seen in game). " if risk_families(doc) else "")
        + f"[url={REPO_URL}#what-works-in-co-op]Full list on GitHub[/url]",
        "",
        "[size=4][b]Help us test[/b][/size]",
        f"Try one with a friend: {bb_escape(', '.join(f['name'] for f in tests(doc)[:5]))}. "
        f"Send a [b]Report a problem[/b] and post the number in the [url={DISCORD}]Discord[/url].",
    ]
    return "\n".join(lines) + "\n"


def bb_install(doc):
    return "\n".join([
        "[size=5][b]Requirements[/b][/size]",
        f"MMORPG Tycoon 2 game build {doc['game_build']} on Steam (Windows x64), Vortex "
        f"{doc['vortex_min_version']} or later and MT2 Mod Framework Runtime {doc['framework_runtime']} or newer. "
        "Every player needs the same Multiplayer and Runtime version.",
        "",
        "[size=5][b]Installation[/b][/size]",
        "[list=1]",
        f"[*]Install the [url={NEXUS_VORTEX}][b]MMORPG Tycoon 2 Vortex Extension[/b][/url] and restart Vortex.",
        "[*]Install the [b]Framework Runtime[/b] [font=Courier New]MT2Framework-&lt;version&gt;-windows-x64.zip"
        f"[/font] from [url={NEXUS_FRAMEWORK}]MT2 Mod Framework[/url] (not the SDK ZIP).",
        "[*]Install the Multiplayer ZIP from this page, enable it and deploy.",
        "[*]Start the game through Steam.",
        "[/list]",
        "If mods show 'Symbolic links are not allowed', move the Vortex Mod Staging Folder to the game's drive "
        f"and set Deployment Method to Hardlink Deployment ([url={VORTEX_STAGING}]details[/url]).",
    ]) + "\n"


# ---------------------------------------------------------------- splicing

def marker(name, edge):
    return f"<!-- status:{name}:{edge} -->"


def splice(text, name, body, path):
    begin, end = marker(name, "begin"), marker(name, "end")
    pattern = re.compile(re.escape(begin) + r"\n.*?" + re.escape(end), re.S)
    if len(pattern.findall(text)) != 1:
        raise StatusError(f"{path.relative_to(ROOT)}: needs exactly one {begin} ... {end} pair")
    return pattern.sub(lambda _m: f"{begin}\n{body}{end}", text)


def build_text(doc, s):
    readme = README.read_text(encoding="utf-8")
    for name, body in (("summary", readme_summary(doc, s)), ("install", readme_install(doc)),
                       ("table", readme_table(doc, s))):
        readme = splice(readme, name, body, README)
    bbcode = BBCODE.read_text(encoding="utf-8")
    for name, body in (("gate", bb_gate(doc)), ("status", bb_status(doc, s)), ("install", bb_install(doc))):
        bbcode = splice(bbcode, name, body, BBCODE)
    return {README: readme, BBCODE: bbcode}


def strip_markers(text):
    return re.sub(r"^<!-- status:[a-z]+:(begin|end) -->\n", "", text, flags=re.M)


# ---------------------------------------------------------------- PNG

def png_fingerprint(doc, s):
    """Hash of everything the graphic shows plus this script, stored in the PNG as a text chunk."""
    source = Path(__file__).read_bytes().replace(b"\r\n", b"\n")
    shown = {
        "header": {k: doc[k] for k in ("mod_version", "game_build", "framework_runtime", "updated")},
        "all": s["all"],
        "groups": [{k: g[k] for k in ("name", "counts", "total")} for g in s["groups"]],
    }
    data = source + json.dumps(shown, sort_keys=True).encode("utf-8")
    return hashlib.sha256(data).hexdigest()


def read_png_text(path):
    """tEXt chunks of a PNG, read with the standard library."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise StatusError(f"{path.relative_to(ROOT)} is not a PNG")
    out, pos = {}, 8
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"tEXt":
            key, _, value = body.partition(b"\0")
            out[key.decode("latin-1")] = value.decode("latin-1")
        elif kind == b"zTXt":
            key, _, rest = body.partition(b"\0")
            out[key.decode("latin-1")] = zlib.decompress(rest[1:]).decode("latin-1")
        pos += 12 + length
    return out


def font_path(bold):
    names = (["seguisb.ttf", "segoeuib.ttf", "arialbd.ttf", "DejaVuSans-Bold.ttf"] if bold
             else ["segoeui.ttf", "arial.ttf", "DejaVuSans.ttf"])
    dirs = [Path("C:/Windows/Fonts"), Path("/usr/share/fonts/truetype/dejavu"), Path("/Library/Fonts")]
    for name in names:
        for folder in dirs:
            if (folder / name).is_file():
                return str(folder / name)
    raise StatusError("no TrueType font found (Segoe UI, Arial or DejaVu Sans)")


def render_png(doc, s, path):
    from PIL import Image, ImageDraw, ImageFont
    from PIL.PngImagePlugin import PngInfo

    bg, panel, text, muted, track = "#14171C", "#1D2128", "#F2F4F7", "#A7AFBC", "#2B313B"
    img = Image.new("RGB", (WIDTH, HEIGHT), bg)
    d = ImageDraw.Draw(img)

    def font(size, bold=False):
        return ImageFont.truetype(font_path(bold), size)

    def hatch(box, colour):
        """Known bug segments: the red of Not in co-op yet with dark stripes, so colour is not the only signal."""
        x0, y0, x1, y1 = (int(v) for v in box)
        w, h = max(1, x1 - x0), max(1, y1 - y0)
        tile = Image.new("RGB", (w, h), colour)
        td = ImageDraw.Draw(tile)
        for x in range(-h, w, 9):
            td.line([(x, h), (x + h, 0)], fill="#5A1A14", width=3)
        img.paste(tile, (x0, y0))

    def warning_icon(x, y, size, colour):
        """Lucide triangle-alert, drawn with lines."""
        w = size
        d.line([(x + w / 2, y + 1), (x + w - 1, y + w - 2), (x + 1, y + w - 2), (x + w / 2, y + 1)],
               fill=colour, width=2, joint="curve")
        d.line([(x + w / 2, y + w * 0.38), (x + w / 2, y + w * 0.6)], fill=colour, width=2)
        d.ellipse([x + w / 2 - 1.5, y + w * 0.72 - 1.5, x + w / 2 + 1.5, y + w * 0.72 + 1.5], fill=colour)

    a = s["all"]
    left, right = 64, WIDTH - 64

    # Title
    d.text((left, 40), "MT2 Multiplayer co-op status", font=font(40, True), fill=text)
    d.text((left, 94), f"{a['total']} features. Proven means two players saw it work in game.",
           font=font(20), fill=muted)

    # Headline bars
    y = 150
    bar_x0, bar_x1 = left + 300, right
    c = a["counts"]
    # Each bar is stacked from the statuses that make up its figure, so the colours keep their meaning.
    headline = (
        ("Proven in co-op", a["proven"], [("works", c["works"]), ("retest", c["retest"] / 2),
                                          ("partly", c["partly"] / 2)]),
        ("Built", a["built"], [("works", c["works"]), ("retest", c["retest"]), ("partly", c["partly"]),
                               ("untested", c["untested"])]),
    )
    for title, value, parts in headline:
        d.rectangle([left - 16, y - 10, right + 16, y + 52], fill=panel)
        d.text((left, y + 2), title, font=font(26, True), fill=text)
        d.text((left + 200, y + 2), f"{pct(value)}%", font=font(26, True), fill=text)
        d.rectangle([bar_x0, y + 8, bar_x1, y + 34], fill=track)
        x = bar_x0
        for key, n in parts:
            w = (bar_x1 - bar_x0) * n / a["total"]
            d.rectangle([x, y + 8, x + w, y + 34], fill=LABEL[key][1])
            x += w
        y += 72

    # Area rows: one stacked bar per area, segments in label order.
    y = 310
    name_w, count_x = 330, right - 150
    row_x0, row_x1 = left + name_w, count_x - 24
    d.text((count_x, y - 30), "Proven", font=font(17, True), fill=muted)
    d.text((count_x + 84, y - 30), "Built", font=font(17, True), fill=muted)
    row_h = 30
    for g in s["groups"]:
        d.text((left, y + 2), g["name"], font=font(19), fill=text)
        x = row_x0
        span = row_x1 - row_x0
        for key, _label, colour, _mark, _meaning in LABELS:
            n = g["counts"][key]
            if not n:
                continue
            w = span * n / g["total"]
            box = [x, y + 5, x + w - 2, y + row_h - 5]
            if key == "bug":
                hatch(box, colour)
            else:
                d.rectangle(box, fill=colour)
            if w >= 26 and key != "bug":
                label = str(n)
                tw = d.textlength(label, font=font(16, True))
                d.text((x + (w - 2 - tw) / 2, y + 5), label, font=font(16, True),
                       fill="#14171C" if key in ("partly", "unknown") else "#FFFFFF")
            x += w
        d.text((count_x, y + 2), f"{pct(g['proven'])}%", font=font(19, True), fill=text)
        d.text((count_x + 84, y + 2), f"{pct(g['built'])}%", font=font(19), fill=muted)
        y += row_h + 3

    # Legend: square swatch plus label text for every status.
    y = HEIGHT - 82
    x = left
    for key, label, colour, _mark, _meaning in LABELS:
        box = [x, y + 3, x + 18, y + 21]
        if key == "bug":
            hatch(box, colour)
            warning_icon(x + 26, y + 1, 20, colour)
            x += 28
        else:
            d.rectangle(box, fill=colour)
        d.text((x + 26, y), f"{label} {a['counts'][key]}", font=font(17), fill=text)
        x += 26 + d.textlength(f"{label} {a['counts'][key]}", font=font(17)) + 30

    footer = (f"Multiplayer {doc['mod_version']}  |  Game build {doc['game_build']}  |  "
              f"Framework Runtime {doc['framework_runtime']}  |  Status of {doc['updated']}  |  "
              f"Tested with {doc['tested_setup']}")
    d.text((left, HEIGHT - 44), footer, font=font(16), fill=muted)

    info = PngInfo()
    info.add_text(PNG_KEY, png_fingerprint(doc, s))
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path, format="PNG", pnginfo=info, optimize=True)


# ---------------------------------------------------------------- entry

def check(doc, s):
    errors = header_errors(doc)
    for path, expected in build_text(doc, s).items():
        if path.read_text(encoding="utf-8") != expected:
            errors.append(f"{path.relative_to(ROOT)} is stale")
    if not PNG.is_file():
        errors.append(f"{PNG.relative_to(ROOT)} is missing")
    elif read_png_text(PNG).get(PNG_KEY) != png_fingerprint(doc, s):
        errors.append(f"{PNG.relative_to(ROOT)} is stale")
    template = TEMPLATE.read_text(encoding="utf-8")
    for key in ("game_build", "vortex_min_version"):
        if doc[key] not in template:
            errors.append(f"{TEMPLATE.relative_to(ROOT)} does not name {key} {doc[key]}")
    summary = SUMMARY.read_text(encoding="utf-8").strip()
    if len(summary) > 240:
        errors.append(f"listing/summary.txt has {len(summary)} characters, Nexus cuts at 240")
    if doc["framework_runtime"] not in summary:
        errors.append(f"listing/summary.txt does not name framework_runtime {doc['framework_runtime']}")
    return errors


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="fail on stale output or a header mismatch")
    mode.add_argument("--nexus", action="store_true", help="print Summary and Description for the Nexus editor")
    args = parser.parse_args(argv)
    try:
        doc = load_status()
        s = summarize(doc)
        if args.check:
            errors = check(doc, s)
            if errors:
                for e in errors:
                    print(f"error: {e}", file=sys.stderr)
                print("Run: python -X utf8 tools/status/render.py", file=sys.stderr)
                return 1
            print(f"co-op status current: {pct(s['all']['proven'])}% proven, {pct(s['all']['built'])}% built, "
                  f"{s['all']['total']} features, {doc['mod_version']} on game build {doc['game_build']}")
            return 0
        if args.nexus:
            text = build_text(doc, s)[BBCODE]
            print("=== SUMMARY ===\n" + SUMMARY.read_text(encoding="utf-8").strip() + "\n")
            print("=== DESCRIPTION ===\n" + strip_markers(text).strip())
            return 0
        errors = header_errors(doc)
        if errors:
            for e in errors:
                print(f"error: {e}", file=sys.stderr)
            return 1
        for path, text in build_text(doc, s).items():
            path.write_text(text, encoding="utf-8", newline="\n")
            print(f"wrote {path.relative_to(ROOT)}")
        try:
            render_png(doc, s, PNG)
            print(f"wrote {PNG.relative_to(ROOT)}")
        except ImportError:
            print("warning: Pillow is not installed, docs/images/coop-status.png was not written "
                  "(pip install pillow)", file=sys.stderr)
        return 0
    except StatusError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
