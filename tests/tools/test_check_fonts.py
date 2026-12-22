# SPDX-License-Identifier: GPL-3.0-or-later
import io
import os
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools"))
import check_fonts  # noqa: E402

ROOT = check_fonts.ROOT


class CheckFontsTest(unittest.TestCase):
    def setUp(self):
        self.allowed = check_fonts.allowed_hashes()
        with open(os.path.join(ROOT, "brand", "fonts", "SofiaSans-Regular.ttf"), "rb") as f:
            self.sofia = f.read()

    def test_brand_font_passes(self):
        self.assertEqual(check_fonts.check_items([("brand/fonts/SofiaSans-Regular.ttf", self.sofia)], self.allowed, "x"), [])

    def test_renamed_brand_font_passes_but_other_font_fails(self):
        self.assertEqual(check_fonts.check_items([("font/font.ttf", self.sofia)], self.allowed, "x"), [])
        problems = check_fonts.check_items([("font/other.otf", b"OTTO not ours")], self.allowed, "x")
        self.assertEqual(len(problems), 1)

    def test_borealis_font_names_fail_whatever_the_content(self):
        for name in ("resources/font/switch_font.ttf", "romfs/SWITCH_ICONS.bin"):
            self.assertEqual(len(check_fonts.check_items([(name, self.sofia)], self.allowed, "x")), 1, name)

    def test_zip_is_checked(self):
        with tempfile.TemporaryDirectory() as d:
            z = os.path.join(d, "sd.zip")
            with zipfile.ZipFile(z, "w") as zf:
                zf.writestr("switch/faina/font.ttf", b"not a brand font")
            self.assertEqual(check_fonts.main(["--zip", z]), 1)

    def test_repository_is_clean(self):
        self.assertEqual(check_fonts.main(["--repo"]), 0)


if __name__ == "__main__":
    unittest.main()
