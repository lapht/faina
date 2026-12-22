#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks Faina translations against the English reference.

Errors (exit code 1): invalid JSON, non-string values, unknown files or keys,
placeholders that differ from English, unknown locale codes, lessons that do
not exist in English.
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
            if miss:
                pct = 100.0 * (len(ref_lessons) - len(miss)) / len(ref_lessons)
                report.warning(d, f"{len(miss)} lessons missing, {pct:.1f}% complete")
    return report


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--root", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    args = p.parse_args(argv)
    r = check(os.path.abspath(args.root))
    print(f"{r.errors} errors, {r.warnings} warnings")
    return 1 if r.errors else 0


if __name__ == "__main__":
    sys.exit(main())
