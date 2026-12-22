#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks Faina translations against the English reference.

Errors (exit code 1): invalid JSON, non-string values, unknown files or keys,
placeholders that differ from English, unknown locale codes, lessons that do
not exist in English. Quizzes (content/quizzes/<locale>/<lesson>.json): invalid
structure, a quiz for a lesson that does not exist, and, compared with English,
different question ids, number of choices, answers or sources.
Warnings: missing keys or lessons, reported with the completion percentage,
so a partial translation is accepted.

Usage: tools/check_i18n.py [--root DIR]
"""
import argparse
import json
import os
import re
import sys

REFERENCE = "en-US"
# Locale codes understood by borealis (library/include/borealis/core/i18n.hpp).
KNOWN_LOCALES = {
    "ja", "en-US", "en-GB", "fr", "fr-CA", "de", "it", "es", "zh-CN", "zh-Hans", "zh-Hant", "zh-TW",
    "ko", "nl", "pt", "pt-BR", "ru", "es-419", "pl", "th", "ja-RYU",
}
PLACEHOLDER = re.compile(r"\{\{|\}\}|\{([^{}]*)\}|[{}]")


class Report:
    def __init__(self):
        self.errors = 0
        self.warnings = 0
        # Completion per locale and part, in percent: {"it": {"strings": 100.0, ...}}.
        self.completion = {}
        self.github = os.environ.get("GITHUB_ACTIONS") == "true"

    def _emit(self, kind, path, msg):
        if self.github:
            print(f"::{kind} file={path}::{msg}")
        else:
            print(f"{kind.upper()}: {path}: {msg}")

    def error(self, path, msg):
        self.errors += 1
        self._emit("error", path, msg)

    def warning(self, path, msg):
        self.warnings += 1
        self._emit("warning", path, msg)

    def info(self, msg):
        print(msg)


def placeholders(text):
    """Returns the set of placeholder names, or None if braces are unbalanced."""
    names = set()
    for m in PLACEHOLDER.finditer(text):
        tok = m.group(0)
        if tok in ("{{", "}}"):
            continue
        if m.group(1) is None or m.group(1) == "":
            return None
        names.add(m.group(1))
    return names


def flatten(obj, prefix, out, path, report):
    if isinstance(obj, dict):
        for k, v in obj.items():
            flatten(v, f"{prefix}.{k}" if prefix else k, out, path, report)
    elif isinstance(obj, str):
        out[prefix] = obj
    else:
        report.error(path, f"'{prefix}' must be a string or an object")


def load_locale(directory, report):
    keys = {}
    files = set()
    for name in sorted(os.listdir(directory)):
        path = os.path.join(directory, name)
        if not name.endswith(".json") or not os.path.isfile(path):
            continue
        files.add(name[:-5])
        try:
            with open(path, encoding="utf-8") as f:
                data = json.load(f)
        except (json.JSONDecodeError, UnicodeDecodeError) as e:
            report.error(path, f"invalid JSON: {e}")
            continue
        if not isinstance(data, dict):
            report.error(path, "the top level must be an object")
            continue
        flat = {}
        flatten(data, name[:-5], flat, path, report)
        for k, v in flat.items():
            keys[k] = (v, path)
    return keys, files


def check(root):
    report = Report()
    i18n = os.path.join(root, "resources", "i18n")
    ref_dir = os.path.join(i18n, REFERENCE)
    if not os.path.isdir(ref_dir):
        report.error(ref_dir, "reference locale missing")
        return report
    ref, ref_files = load_locale(ref_dir, report)
    for key, (text, path) in ref.items():
        if placeholders(text) is None:
            report.error(path, f"'{key}': unbalanced braces (use {{{{ and }}}} for literal braces)")

    for loc in sorted(os.listdir(i18n)):
        loc_dir = os.path.join(i18n, loc)
        if loc == REFERENCE or not os.path.isdir(loc_dir):
            continue
        if loc not in KNOWN_LOCALES:
            report.error(loc_dir, f"unknown locale code '{loc}'; use one of: {', '.join(sorted(KNOWN_LOCALES))}")
            continue
        keys, files = load_locale(loc_dir, report)
        for f in sorted(files - ref_files):
            report.error(os.path.join(loc_dir, f + ".json"), "file does not exist in en-US")
        for key, (text, path) in sorted(keys.items()):
            if key not in ref:
                report.error(path, f"unknown key '{key}' (not in en-US)")
                continue
            got, want = placeholders(text), placeholders(ref[key][0])
            if got is None:
                report.error(path, f"'{key}': unbalanced braces")
            elif got != want:
                report.error(path, f"'{key}': placeholders {sorted(got)} differ from English {sorted(want)}")
        missing = [k for k in ref if k not in keys]
        done = 100.0 * (len(ref) - len(missing)) / len(ref) if ref else 100.0
        report.completion.setdefault(loc, {})["strings"] = round(done, 1)
        if missing:
            report.warning(loc_dir, f"{len(missing)} missing keys, {done:.1f}% complete (English is used for the rest)")
            for k in missing[:20]:
                report.info(f"  missing: {k}")
        else:
            report.info(f"{loc}: 100% complete")

    lessons = os.path.join(root, "content", "lessons")
    ref_lessons = set()
    if os.path.isdir(os.path.join(lessons, REFERENCE)):
        ref_lessons = {n[:-3] for n in os.listdir(os.path.join(lessons, REFERENCE)) if n.endswith(".md")}
    if os.path.isdir(lessons):
        for loc in sorted(os.listdir(lessons)):
            d = os.path.join(lessons, loc)
            if loc == REFERENCE or not os.path.isdir(d):
                continue
            if loc not in KNOWN_LOCALES:
                report.error(d, f"unknown locale code '{loc}'")
                continue
            have = {n[:-3] for n in os.listdir(d) if n.endswith(".md")}
            for extra in sorted(have - ref_lessons):
                report.error(os.path.join(d, extra + ".md"), "lesson does not exist in en-US")
            miss = ref_lessons - have
            pct = 100.0 * (len(ref_lessons) - len(miss)) / len(ref_lessons) if ref_lessons else 100.0
            report.completion.setdefault(loc, {})["lessons"] = round(pct, 1)
            if miss:
                report.warning(d, f"{len(miss)} lessons missing, {pct:.1f}% complete")
    check_quizzes(root, ref_lessons, report)
    return report


QUIZ_TEXT = ("question", "explain", "source")


def load_quiz(path, report):
    """Returns the list of questions, or None after reporting an error."""
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        report.error(path, f"invalid JSON: {e}")
        return None
    qs = data.get("questions") if isinstance(data, dict) else None
    if not isinstance(qs, list) or not 1 <= len(qs) <= 10:
        report.error(path, "needs a 'questions' list with 1 to 10 items")
        return None
    seen = set()
    for i, q in enumerate(qs):
        ok = isinstance(q, dict) and isinstance(q.get("id"), str) and q["id"] not in seen
        ok = ok and all(isinstance(q.get(k), str) and q.get(k).strip() for k in QUIZ_TEXT)
        ok = ok and isinstance(q.get("choices"), list) and 2 <= len(q["choices"]) <= 4
        ok = ok and all(isinstance(c, str) and c.strip() for c in q.get("choices", []))
        ok = ok and isinstance(q.get("answer"), int) and 0 <= q["answer"] < len(q.get("choices", []))
        if not ok:
            report.error(path, f"question {i}: needs a unique id, question, 2-4 choices, a valid answer index, explain and source")
            return None
        seen.add(q["id"])
    return qs


def check_quizzes(root, ref_lessons, report):
    base = os.path.join(root, "content", "quizzes")
    if not os.path.isdir(base):
        return
    ref_dir = os.path.join(base, REFERENCE)
    ref = {}
    if os.path.isdir(ref_dir):
        for n in sorted(os.listdir(ref_dir)):
            if n.endswith(".json"):
                qs = load_quiz(os.path.join(ref_dir, n), report)
                if qs is not None:
                    ref[n[:-5]] = qs
    for lesson in sorted(set(ref) - ref_lessons):
        report.error(os.path.join(ref_dir, lesson + ".json"), "quiz for a lesson that does not exist")
    for loc in sorted(os.listdir(base)):
        d = os.path.join(base, loc)
        if loc == REFERENCE or not os.path.isdir(d):
            continue
        if loc not in KNOWN_LOCALES:
            report.error(d, f"unknown locale code '{loc}'")
            continue
        have = {n[:-5] for n in os.listdir(d) if n.endswith(".json")}
        for lesson in sorted(have):
            path = os.path.join(d, lesson + ".json")
            if lesson not in ref:
                report.error(path, "quiz does not exist in en-US")
                continue
            qs = load_quiz(path, report)
            if qs is None:
                continue
            want = [(q["id"], len(q["choices"]), q["answer"], q["source"]) for q in ref[lesson]]
            got = [(q["id"], len(q["choices"]), q["answer"], q["source"]) for q in qs]
            if want != got:
                report.error(path, "questions must match en-US: same ids in the same order, number of choices, answer and source")
        miss = set(ref) - have
        pct = 100.0 * (len(ref) - len(miss)) / len(ref) if ref else 100.0
        report.completion.setdefault(loc, {})["quizzes"] = round(pct, 1)
        if miss:
            report.warning(d, f"{len(miss)} quizzes missing, {pct:.1f}% complete")


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--root", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    p.add_argument("--json", metavar="PATH", help="also write the completion of each language to PATH (used by the website)")
    args = p.parse_args(argv)
    r = check(os.path.abspath(args.root))
    if args.json:
        data = {"reference": REFERENCE, "parts": ["strings", "lessons", "quizzes"], "locales": r.completion}
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(data, f, indent=2, sort_keys=True)
            f.write("\n")
    print(f"{r.errors} errors, {r.warnings} warnings")
    return 1 if r.errors else 0


if __name__ == "__main__":
    sys.exit(main())
