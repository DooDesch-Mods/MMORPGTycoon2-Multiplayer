"""A family enable must not read its runtime image base before families::prove or install sets it.

The generic family runtime reads the game module base from the resolver receipt inside prove(). A family
runtime starts with image 0, so a code read placed before prove() reads a low address that is not mapped:
the management family failed this way with "native placement UI page unreadable" and no co-op world could
start. This test fails when a function that calls prove() or install() uses the image base before that call.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FAMILIES = ROOT / 'src' / 'game' / 'families'
SETS_IMAGE = re.compile(r'\b(?:prove|install)\(\s*family\s*,\s*\w+(?:->|\.)thread\s*,\s*(\w+(?:->|\.)image)\s*,')


def uses_before(text, call):
    """Image uses between the start of the enclosing function and the call that sets the image."""
    start = text.rfind('\nbool ', 0, call.start())
    image = re.escape(call.group(1))
    return [m.group(0) for m in re.finditer(image + r'\s*\+', text[start:call.start()])]


class FamilyImageOrder(unittest.TestCase):
    def test_no_image_read_before_prove(self):
        calls = 0
        for path in sorted(FAMILIES.rglob('*')):
            if path.suffix not in ('.cpp', '.inc', '.h'):
                continue
            text = path.read_text(encoding='utf-8', errors='replace')
            for call in SETS_IMAGE.finditer(text):
                calls += 1
                with self.subTest(file=str(path.relative_to(ROOT))):
                    self.assertEqual(uses_before(text, call), [], 'image base used before it is set')
        self.assertGreater(calls, 0, 'no family calls prove() or install(); the pattern no longer matches the code')


if __name__ == '__main__':
    unittest.main()
