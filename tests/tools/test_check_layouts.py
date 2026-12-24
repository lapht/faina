# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/check_layouts.py."""
import json
import os
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import check_layouts  # noqa: E402


def layout(**over):
    base = {"id": "xx", "name": {"en-US": "X", "it": "X"}, "hosts": {"en-US": "h", "it": "h"},
            "chars": {}, "missing": [chr(c) for c in range(0x20, 0x7F) if chr(c) not in "ab"]}
    base["chars"] = {"a": "KeyA", "b": "Shift+KeyA"}
    base.update(over)
    return base


class CheckLayoutsTest(unittest.TestCase):
    def run_on(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "xx.json")
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
            return check_layouts.check(path)

    def test_repository_layouts_pass(self):
        self.assertEqual(check_layouts.main([]), 0)

    def test_valid(self):
        self.assertEqual(self.run_on(json.dumps(layout())), [])

    def test_duplicate_character(self):
        text = json.dumps(layout())[:-1] + ', "id": "xx"}'
        self.assertTrue(any("duplicate" in e for e in self.run_on(text)))

    def test_same_keys(self):
        errs = self.run_on(json.dumps(layout(chars={"a": "KeyA", "b": "KeyA"})))
        self.assertTrue(any("same keys" in e for e in errs))

    def test_unknown_usage_and_modifier(self):
        self.assertTrue(self.run_on(json.dumps(layout(chars={"a": "KeyAA", "b": "KeyB"}))))
        self.assertTrue(self.run_on(json.dumps(layout(chars={"a": "Hyper+KeyA", "b": "KeyB"}))))

    def test_ascii_coverage_and_names(self):
        errs = self.run_on(json.dumps(layout(missing=[])))
        self.assertTrue(any("printable ASCII" in e for e in errs))
        errs = self.run_on(json.dumps(layout(name={"en-US": "X"})))
        self.assertTrue(any('"name"' in e for e in errs))
        errs = self.run_on(json.dumps(layout(id="yy")))
        self.assertTrue(any('"id"' in e for e in errs))


if __name__ == "__main__":
    unittest.main()
