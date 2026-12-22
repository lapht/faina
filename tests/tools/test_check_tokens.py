# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/check_tokens.py, on temporary copies of brand/tokens*."""
import os
import shutil
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import check_tokens  # noqa: E402


class CheckTokensTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="faina-tokens-")
        shutil.copy(os.path.join(ROOT, "brand", "tokens.json"), self.tmp)
        shutil.copytree(os.path.join(ROOT, "brand", "tokens"), os.path.join(self.tmp, "tokens"))

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def edit(self, rel, old, new):
        path = os.path.join(self.tmp, rel)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        self.assertIn(old, text)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text.replace(old, new, 1))

    def test_repository_passes(self):
        self.assertEqual(check_tokens.check(os.path.join(ROOT, "brand")), [])

    def test_css_value_differs(self):
        self.edit("tokens/tokens.css", "--faina-amber: #FFB020;", "--faina-amber: #FFB021;")
        errors = check_tokens.check(self.tmp)
        self.assertEqual(len(errors), 1)
        self.assertIn("--faina-amber", errors[0])

    def test_header_value_differs(self):
        self.edit("tokens/faina_colors.h", "coral = 0xFF5C5CFF", "coral = 0xFF5C5DFF")
        errors = check_tokens.check(self.tmp)
        self.assertEqual(len(errors), 1)
        self.assertIn("coral", errors[0])

    def test_camel_case_maps_to_kebab_case(self):
        self.edit("tokens/tokens.css", "--faina-amber-deep:", "--faina-amberdeep:")
        errors = check_tokens.check(self.tmp)
        self.assertTrue(any("missing --faina-amber-deep" in e for e in errors), errors)
        self.assertTrue(any("--faina-amberdeep is not in tokens.json" in e for e in errors), errors)

    def test_new_json_colour_must_reach_both_files(self):
        self.edit("tokens.json", '"night": "#12101C",', '"night": "#12101C",\n  "ink": "#000000",')
        errors = check_tokens.check(self.tmp)
        self.assertEqual(len(errors), 2, errors)

    def test_case_of_hex_digits_does_not_matter(self):
        self.edit("tokens/tokens.css", "#FFB020;", "#ffb020;")
        self.assertEqual(check_tokens.check(self.tmp), [])

    def test_severity_outside_palette_fails(self):
        self.edit("tokens.json", '"risk": "#FF5C5C"', '"risk": "#FF0000"')
        errors = check_tokens.check(self.tmp)
        self.assertEqual(len(errors), 1)
        self.assertIn("severity.risk", errors[0])

    def test_alpha_must_be_opaque(self):
        self.edit("tokens/faina_colors.h", "night = 0x12101CFF", "night = 0x12101C80")
        self.assertEqual(len(check_tokens.check(self.tmp)), 1)


if __name__ == "__main__":
    unittest.main()
