# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/check_i18n.py. Fake locales live in temporary copies of the
repository's resources, never in the repository itself."""
import contextlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import check_i18n  # noqa: E402


class CheckI18nTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="faina-i18n-")
        shutil.copytree(os.path.join(ROOT, "resources"), os.path.join(self.tmp, "resources"))
        shutil.copytree(os.path.join(ROOT, "content"), os.path.join(self.tmp, "content"))
        self.de = os.path.join(self.tmp, "resources", "i18n", "de")
        os.makedirs(self.de)

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def write(self, name, data, raw=False):
        with open(os.path.join(self.de, name), "w", encoding="utf-8") as f:
            f.write(data if raw else json.dumps(data))

    def run_check(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            report = check_i18n.check(self.tmp)
        return report, out.getvalue()

    def test_repository_passes(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            report = check_i18n.check(ROOT)
        self.assertEqual(report.errors, 0, out.getvalue())

    def test_partial_translation_warns_with_percentage(self):
        self.write("finding.json", {"telnet_open": {"title": "Telnet offen auf Port {port}"}})
        report, out = self.run_check()
        self.assertEqual(report.errors, 0, out)
        self.assertGreaterEqual(report.warnings, 1)
        self.assertIn("% complete", out)

    def test_completion_is_exported(self):
        self.write("finding.json", {"telnet_open": {"title": "Telnet offen auf Port {port}"}})
        os.makedirs(os.path.join(self.tmp, "content", "lessons", "de"))
        out_path = os.path.join(self.tmp, "completion.json")
        with contextlib.redirect_stdout(io.StringIO()):
            check_i18n.main(["--root", self.tmp, "--json", out_path])
        with open(out_path, encoding="utf-8") as f:
            data = json.load(f)
        de = data["locales"]["de"]
        self.assertGreater(de["strings"], 0)
        self.assertLess(de["strings"], 100)
        self.assertEqual(de["lessons"], 0)
        self.assertEqual(data["locales"]["it"]["lessons"], 100)

    def test_wrong_placeholder_fails(self):
        self.write("finding.json", {"telnet_open": {"title": "Telnet offen auf Port {porta}"}})
        report, out = self.run_check()
        self.assertGreater(report.errors, 0)
        self.assertIn("placeholders", out)

    def test_missing_placeholder_fails(self):
        self.write("finding.json", {"telnet_open": {"title": "Telnet offen"}})
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)

    def test_unknown_key_fails(self):
        self.write("finding.json", {"telnet_open": {"titel": "Telnet"}})
        report, out = self.run_check()
        self.assertGreater(report.errors, 0)
        self.assertIn("unknown key", out)

    def test_unknown_file_fails(self):
        self.write("extra.json", {"a": "b"})
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)

    def test_invalid_json_fails(self):
        self.write("finding.json", '{"telnet_open": ', raw=True)
        report, out = self.run_check()
        self.assertGreater(report.errors, 0)
        self.assertIn("invalid JSON", out)

    def test_non_string_value_fails(self):
        self.write("common.json", {"app_name": 3})
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)

    def test_unbalanced_braces_fail(self):
        self.write("finding.json", {"telnet_open": {"title": "Telnet {port"}})
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)

    def test_escaped_braces_are_not_placeholders(self):
        self.assertEqual(check_i18n.placeholders("a {{b}} {c}"), {"c"})

    def test_unknown_locale_code_fails(self):
        os.makedirs(os.path.join(self.tmp, "resources", "i18n", "klingon"))
        report, out = self.run_check()
        self.assertGreater(report.errors, 0)
        self.assertIn("unknown locale code", out)

    def test_lesson_not_in_english_fails(self):
        d = os.path.join(self.tmp, "content", "lessons", "de")
        os.makedirs(d)
        with open(os.path.join(d, "not-a-lesson.md"), "w", encoding="utf-8") as f:
            f.write("# x\n")
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)

    def test_missing_lessons_warn(self):
        d = os.path.join(self.tmp, "content", "lessons", "de")
        os.makedirs(d)
        report, out = self.run_check()
        self.assertEqual(report.errors, 0, out)
        self.assertIn("lessons missing", out)

    def quiz_de(self, lesson="jwt"):
        src = os.path.join(self.tmp, "content", "quizzes", "it", lesson + ".json")
        with open(src, encoding="utf-8") as f:
            data = json.load(f)
        d = os.path.join(self.tmp, "content", "quizzes", "de")
        os.makedirs(d, exist_ok=True)
        return data, os.path.join(d, lesson + ".json")

    def write_json(self, path, data):
        with open(path, "w", encoding="utf-8") as f:
            json.dump(data, f)

    def test_translated_quiz_passes(self):
        data, path = self.quiz_de()
        self.write_json(path, data)
        report, out = self.run_check()
        self.assertEqual(report.errors, 0, out)
        self.assertIn("quizzes missing", out)

    def test_quiz_with_a_different_answer_fails(self):
        data, path = self.quiz_de()
        q = data["questions"][0]
        q["answer"] = (q["answer"] + 1) % len(q["choices"])
        self.write_json(path, data)
        report, out = self.run_check()
        self.assertGreater(report.errors, 0)
        self.assertIn("must match en-US", out)

    def test_quiz_with_a_missing_question_fails(self):
        data, path = self.quiz_de()
        data["questions"].pop()
        self.write_json(path, data)
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)

    def test_quiz_without_source_fails(self):
        data, path = self.quiz_de()
        del data["questions"][1]["source"]
        self.write_json(path, data)
        report, out = self.run_check()
        self.assertGreater(report.errors, 0)
        self.assertIn("source", out)

    def test_quiz_for_unknown_lesson_fails(self):
        data, path = self.quiz_de()
        self.write_json(path.replace("jwt.json", "not-a-lesson.json"), data)
        report, _ = self.run_check()
        self.assertGreater(report.errors, 0)


if __name__ == "__main__":
    unittest.main()
