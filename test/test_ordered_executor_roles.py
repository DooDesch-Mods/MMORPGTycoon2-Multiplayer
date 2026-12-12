"""Ordered executors run on every peer, so none may reject by role.

Under command lockstep every peer executes each ordered command itself. A function that returns an
action Outcome is a command executor. A role read inside one (``Config::instance().is_host``,
``Role::Host``, ``Role::Client``) is allowed only on a line that also checks that the command is not
ordered (``!ordered`` or ``!...authority::active()``): that branch is the non-ordered UI entry, which
stays Host-only. A role read that only picks the single peer that originates a follow-up input, which
another channel then delivers to every peer, names its reason in a ``// role-origin: <reason>``
comment on the same line.
"""
import pathlib
import re
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCES = ROOT / 'src' / 'game'
EXECUTOR = re.compile(r'^[ \t]*(?:static[ \t]+)?(?:(?:action|a|action_session|mt2mp::action_session)::)?Outcome[ \t]+([A-Za-z_]\w*(?:::\w+)*)[ \t]*\(', re.M)
ROLE = re.compile(r'Config::instance\(\)\.is_host\b|\bRole::(?:Host|Client)\b|\bis_host\(\)')
NON_ORDERED = re.compile(r'!\s*ordered\b|!\s*(?:\w+::)*authority::active\(\)')
ORIGIN = re.compile(r'//\s*role-origin:\s*\S')
# Checks that the configured role matches the session role reject no peer by role.
CONSISTENCY = re.compile(r'Config::instance\(\)\.is_host\s*[!=]=\s*\(\s*[\w.>-]*role\s*==\s*(?:\w+::)*Role::Host\s*\)')
TERNARY = re.compile(r'\bordered\s*\?')


def ordered_branch_reads(line):
    """Return True when a role read sits outside the non-ordered branch of the line."""
    line = CONSISTENCY.sub('', line)
    if not ROLE.search(line) or NON_ORDERED.search(line):
        return False
    ternary = TERNARY.search(line)
    if not ternary:
        return True
    depth, colon, end = 0, None, len(line)
    for i in range(ternary.end(), len(line)):
        ch = line[i]
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            if depth == 0:
                end = i
                break
            depth -= 1
        elif ch == ':' and depth == 0 and colon is None and line[i - 1] != ':' and line[i + 1:i + 2] != ':':
            colon = i
    if colon is None:
        return True
    return any(not colon < m.start() < end for m in ROLE.finditer(line))


def strip(text):
    """Blank comments and string literals but keep offsets and line breaks."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(''.join(ch if ch == '\n' else ' ' for ch in text[i:j]))
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(c + ' ' * (j - i - 2) + c if j - i >= 2 else text[i:j])
            i = j
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def body(text, start):
    """Return (open, close) offsets of the function body after a declarator, or None."""
    depth, i, n = 0, text.find('(', start), len(text)
    while i < n:
        if text[i] == '(':
            depth += 1
        elif text[i] == ')':
            depth -= 1
            if depth == 0:
                break
        i += 1
    j = i + 1
    while j < n and text[j] not in '{;':
        j += 1
    if j >= n or text[j] == ';':
        return None
    depth, k = 0, j
    while k < n:
        if text[k] == '{':
            depth += 1
        elif text[k] == '}':
            depth -= 1
            if depth == 0:
                return j, k
        k += 1
    return None


def violations():
    found = []
    for path in sorted(SOURCES.rglob('*')):
        if path.suffix not in ('.cpp', '.inc', '.h'):
            continue
        raw = path.read_text(encoding='utf-8', errors='replace')
        raw_lines = raw.split('\n')
        text = strip(raw)
        for match in EXECUTOR.finditer(text):
            span = body(text, match.end() - 1)
            if not span:
                continue
            first_line = text.count('\n', 0, span[0]) + 1
            for offset, line in enumerate(text[span[0]:span[1]].split('\n')):
                if ordered_branch_reads(line) and not ORIGIN.search(raw_lines[first_line + offset - 1]):
                    rel = path.relative_to(ROOT).as_posix()
                    found.append(f'{rel}:{first_line + offset} {match.group(1)}: {line.strip()[:160]}')
    return found


class OrderedExecutorRoles(unittest.TestCase):
    def test_scanner_finds_executors(self):
        count = sum(len(EXECUTOR.findall(strip(p.read_text(encoding='utf-8', errors='replace'))))
                    for p in SOURCES.rglob('*') if p.suffix in ('.cpp', '.inc', '.h'))
        self.assertGreater(count, 50, 'executor scan matched too few Outcome functions')

    def test_rule_flags_role_rejection(self):
        sample = strip('action::Outcome perform(int x){\n if(!Config::instance().is_host)return action::Outcome::RejectedNoEffect;\n}\n')
        match = EXECUTOR.search(sample)
        span = body(sample, match.end() - 1)
        lines = sample[span[0]:span[1]].split('\n')
        self.assertTrue(any(ordered_branch_reads(l) for l in lines))
        guarded = 'if(!ordered&&!Config::instance().is_host)return action::Outcome::RejectedNoEffect;'
        self.assertFalse(ordered_branch_reads(guarded))
        self.assertFalse(ordered_branch_reads("ok=(ordered?check(c):(pending||c.role==a::Role::Client));"))
        self.assertTrue(ordered_branch_reads("ok=(ordered?c.role==a::Role::Host:pending);"))
        self.assertFalse(ordered_branch_reads("if(Config::instance().is_host!=(c.role==a::Role::Host))return;"))

    def test_no_ordered_executor_rejects_by_role(self):
        found = violations()
        self.assertEqual(found, [], 'ordered executors read the peer role outside a non-ordered guard:\n' + '\n'.join(found))


if __name__ == '__main__':
    if '--list' in sys.argv:
        print('\n'.join(violations()))
        sys.exit(0)
    unittest.main()
