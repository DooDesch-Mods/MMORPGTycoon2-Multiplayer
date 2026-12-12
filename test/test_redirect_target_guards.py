"""Guards on the preview ID redirect targets must check the original bytes, not the live ones.

The preview ID redirect hooks FindUID (0x481f60) and the object constructor (0x4821c0). A guard
that compares the live entry bytes of either function sees the hook jump and rejects the
exact build. Every pin of these functions (prologue bytes or a body SHA) therefore needs one
of the original-byte helpers: within the code that follows an inline guard list, or inside
every loop over a namespace-level code table.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TARGETS = {0x481f60, 0x4821c0}
PIN = re.compile(
    r'\\x53\\x45\\x31\\xc0\\x48\\x85\\xc9'                          # FindUID prologue, string form
    r'|0x53,\s*0x45,\s*0x31,\s*0xc0,\s*0x48,\s*0x85,\s*0xc9'          # FindUID prologue, array form
    r'|d2c2be1bb3209723b1b5fe48ad4aaf8bb1c8676b35caaa63b000f5b298e090af'  # FindUID, 176 bytes
    r'|f4623135fdbfb8588e0865c33e38c2f987c67a0b1926b0a12e672f1e0cdcd90f'  # FindUID, 164 bytes
    r'|327549e3fad881fad80abc3530909a8faa241df5036987d2f0c6935b7e3d12e1', re.IGNORECASE)  # constructor
HELPER = re.compile(r'\b(?:verify_original_bytes|verify_original_hash|verify_code)\s*\(')
WINDOW = 60
# The redirect itself compares both bodies once, before it installs its own hooks.
HOOK_OWNER = 'src/game/preview_id_redirect_native.h'
TABLE_DECLARATION = re.compile(r'^\s*inline\s+constexpr\b[^=;]*?\b(\w+)\s*(?:\[\s*\])?\s*=?\s*\{')
RVA_LIST = re.compile(r'for\s*\(\s*(?:const\s+)?(?:auto|uintptr_t)\s+(\w+)\s*:\s*(\{[^}]*\}|\w+)\s*\)')


def sources():
    return {path.relative_to(ROOT).as_posix(): path.read_text(encoding='utf-8', errors='replace')
            for folder in ('src', 'include') for path in (ROOT / folder).rglob('*')
            if path.suffix in {'.h', '.hpp', '.cpp', '.inc'}}


def matching(text, start, opening, closing):
    depth = 0
    for index in range(start, len(text)):
        if text[index] == opening:
            depth += 1
        elif text[index] == closing:
            depth -= 1
            if depth == 0:
                return index
    return len(text) - 1


def loop_body(text, start):
    """Header and body of the for loop that starts at start."""
    header_end = matching(text, text.index('(', start), '(', ')')
    index = header_end + 1
    while index < len(text) and text[index].isspace():
        index += 1
    if index < len(text) and text[index] == '{':
        return text[start:matching(text, index, '{', '}') + 1]
    depth = 0
    for cursor in range(index, len(text)):
        char = text[cursor]
        if char in '({':
            depth += 1
        elif char in ')}':
            depth -= 1
            if depth == 0 and char == '}':
                return text[start:cursor + 1]
        elif char == ';' and depth == 0:
            return text[start:cursor + 1]
    return text[start:]


def rvas(literal, text):
    """Integer RVAs of a brace list or of a named array in the same file."""
    if not literal.startswith('{'):
        found = re.search(rf'\b{literal}\s*=\s*(\{{[^}}]*\}})', text)
        literal = found.group(1) if found else ''
    return {int(value, 16) for value in re.findall(r'0x[0-9a-fA-F]+', literal)}


def skips_targets(text, loop_start):
    """A table lookup by RVA inside a loop over an RVA list without the redirect targets."""
    body = loop_body(text, loop_start)
    if not re.search(r'\.rva\s*==\s*\w+', body):
        return False
    window = text[max(0, loop_start - 400):loop_start]
    lists = list(RVA_LIST.finditer(window))
    return bool(lists) and not (rvas(lists[-1].group(2), text) & TARGETS)


def table_of(lines, line_number):
    """Name of the namespace-level constexpr table the pin on line_number belongs to, if any."""
    for index in range(line_number, -1, -1):
        found = TABLE_DECLARATION.match(lines[index])
        if found:
            return found.group(1)
        if lines[index].rstrip().endswith((';', '}')) and index != line_number:
            return None
    return None


def namespace_of(text, position):
    """Innermost namespace name declared before position."""
    names = re.findall(r'namespace\s+([\w:]+)\s*\{', text[:position])
    return names[-1].split('::')[-1] if names else ''


def table_loops(files, header, namespace, table):
    """Loops over a table: qualified by its namespace anywhere, any form in the header and its includers."""
    base = re.escape(header.rsplit('/', 1)[-1])
    includers = {header} | {name for name, text in files.items()
                            if re.search(rf'#include\s+"(?:[^"]*/)?{base}"', text)}
    qualified = re.compile(rf'for\s*\([^;)]*:\s*(?:\w+::)*{namespace}::{table}\s*\)') if namespace else None
    loose = re.compile(rf'for\s*\([^;)]*:\s*(?:\w+::)*{table}\s*\)')
    found = []
    for name, text in files.items():
        pattern = loose if name in includers else qualified
        if pattern:
            found += [(name, loop.start()) for loop in pattern.finditer(text)]
    return found


def unguarded(files):
    """Pins of the redirect targets without an original-byte helper where they are checked."""
    problems = []
    for name, text in sorted(files.items()):
        if name == HOOK_OWNER:
            continue
        lines = text.splitlines()
        for match in PIN.finditer(text):
            line = text.count('\n', 0, match.start())
            table = table_of(lines, line)
            if table is None:
                if not HELPER.search('\n'.join(lines[line:line + WINDOW])):
                    problems.append(f'{name}:{line + 1} compares live bytes without an original-byte helper')
                continue
            loops = table_loops(files, name, namespace_of(text, match.start()), table)
            if not loops:
                problems.append(f'{name}:{line + 1} table {table} has no loop that checks it')
            for user, start in loops:
                user_text = files[user]
                if HELPER.search(loop_body(user_text, start)) or skips_targets(user_text, start):
                    continue
                problems.append(f'{user}:{user_text.count(chr(10), 0, start) + 1} checks table {table} without an original-byte helper')
    return sorted(set(problems))


class RedirectTargetGuardTest(unittest.TestCase):
    def test_redirect_target_pins_use_the_original_bytes(self):
        self.assertEqual(unguarded(sources()), [])

    def test_scan_still_finds_the_known_guards(self):
        files = sources()
        pinned = {name for name, text in files.items() if PIN.search(text)}
        for name in ('src/game/object_identity/remove_runtime/copy/world_prop_reader.cpp',
                     'src/game/subscriber_lifecycle/native_codes.h', 'src/game/monster_action_codes.h',
                     'src/game/ability_edit_codes.h', 'src/game/families/management/runtime.cpp', HOOK_OWNER):
            self.assertIn(name, pinned)

    def test_live_guard_is_found(self):
        source = {'src/game/x.cpp': 'const Guard g[]={{0x481f60,"\\x53\\x45\\x31\\xc0\\x48\\x85\\xc9",7}};\n'
                                    'for(auto& c:g) if(memcmp(base+c.rva,c.bytes,c.size)) return false;\n'}
        self.assertEqual(len(unguarded(source)), 1)

    def test_original_byte_guard_passes(self):
        source = {'src/game/x.cpp': 'const Guard g[]={{0x481f60,"\\x53\\x45\\x31\\xc0\\x48\\x85\\xc9",7}};\n'
                                    'for(auto& c:g) if(!verify_original_bytes(base+c.rva,live,c.bytes,c.size,e)) return false;\n'}
        self.assertEqual(unguarded(source), [])

    def test_table_loop_without_helper_is_found(self):
        source = {
            'src/game/codes.h': 'inline constexpr Code codes[]{\n'
                                '    {0x481f60,176,"d2c2be1bb3209723b1b5fe48ad4aaf8bb1c8676b35caaa63b000f5b298e090af"},\n};\n',
            'src/game/use.cpp': '#include "codes.h"\n'
                                'for(const auto& c:codes){read(c);if(sha(c)!=c.sha)return false;}\n'}
        self.assertEqual(unguarded(source), ['src/game/use.cpp:2 checks table codes without an original-byte helper'])

    def test_lookup_over_other_rvas_passes(self):
        source = {
            'src/game/codes.h': 'inline constexpr Code codes[]={\n'
                                '    {0x481f60,{0x53,0x45,0x31,0xc0,0x48,0x85,0xc9}},\n};\n',
            'src/game/use.cpp': '#include "codes.h"\n'
                                'for(const auto rva:{uintptr_t(0x8a7a60)}){\n'
                                '    for(const auto& code:codes)if(code.rva==rva){if(bytes!=code.bytes)return false;}\n}\n'
                                'for(const auto& c:codes){if(!verify_code(base+c.rva,c.bytes.data(),16,e))return false;}\n'}
        self.assertEqual(unguarded(source), [])


if __name__ == '__main__':
    unittest.main()
