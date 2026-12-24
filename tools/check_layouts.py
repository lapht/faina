#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the keyboard layout files of the USB Script Studio (data/layouts/*.json, #18).

Each file: valid JSON without duplicate keys, "id" equal to the file name, a name and a
"hosts" text in English and Italian, every value a known key code with known modifiers
(docs/LAYOUTS.md), no two characters on the same keys, and every printable ASCII
character either in "chars" or listed in "missing".
"""
import argparse
import json
import os
import sys

# W3C UI Events "code" names accepted by core/src/keyboard_layout.cpp.
CODES = {f"Key{c}" for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ"} | {f"Digit{d}" for d in "0123456789"} | {
    "Enter", "Tab", "Space", "Minus", "Equal", "BracketLeft", "BracketRight", "Backslash",
    "IntlHash", "Semicolon", "Quote", "Backquote", "Comma", "Period", "Slash", "IntlBackslash",
    "IntlRo", "IntlYen"}
MODIFIERS = ["Shift", "AltGr", "Alt", "Ctrl"]
LOCALES = ["en-US", "it"]


def no_duplicates(pairs):
    seen = {}
    for k, v in pairs:
        if k in seen:
            raise ValueError(f'duplicate key "{k}"')
        seen[k] = v
    return seen


def stroke_ok(spec):
    if not isinstance(spec, str):
        return False
    parts = spec.split("+")
    mods, code = parts[:-1], parts[-1]
    return code in CODES and all(m in MODIFIERS for m in mods) and len(set(mods)) == len(mods)


def check(path):
    errors = []
    name = os.path.basename(path)
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f, object_pairs_hook=no_duplicates)
    except (ValueError, UnicodeDecodeError) as e:
        return [f"{name}: {e}"]
    if data.get("id") + ".json" != name if isinstance(data.get("id"), str) else True:
        errors.append(f'{name}: "id" must be the file name without .json')
    for field in ("name", "hosts"):
        texts = data.get(field)
        if not isinstance(texts, dict) or any(not isinstance(texts.get(loc), str) or not texts.get(loc) for loc in LOCALES):
            errors.append(f'{name}: "{field}" needs a text for each of {", ".join(LOCALES)}')
    chars = data.get("chars")
    if not isinstance(chars, dict) or not chars:
        return errors + [f'{name}: "chars" is missing']
    used = {}
    for ch, value in chars.items():
        if len(ch) != 1:
            errors.append(f'{name}: "{ch}" must be one character')
        strokes = value if isinstance(value, list) else [value]
        if not strokes or len(strokes) > 4 or not all(stroke_ok(s) for s in strokes):
            errors.append(f'{name}: "{ch}": unknown key or modifier in {value!r}')
            continue
        key = tuple("+".join(sorted(s.split("+")[:-1]) + [s.split("+")[-1]]) for s in strokes)
        if key in used:
            errors.append(f'{name}: "{ch}" and "{used[key]}" use the same keys {value!r}')
        used[key] = ch
    missing = data.get("missing", [])
    if not isinstance(missing, list) or any(not isinstance(m, str) or len(m) != 1 or m in chars for m in missing):
        errors.append(f'{name}: "missing" must list single characters that are not in "chars"')
        missing = []
    for code in range(0x20, 0x7F):
        c = chr(code)
        if c not in chars and c not in missing:
            errors.append(f'{name}: printable ASCII "{c}" is neither in "chars" nor in "missing"')
    return errors


def main(argv=None):
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("files", nargs="*", help="layout files (default: data/layouts/*.json)")
    a = ap.parse_args(argv)
    files = a.files or sorted(os.path.join(root, "data/layouts", f) for f in os.listdir(os.path.join(root, "data/layouts"))
                              if f.endswith(".json"))
    errors = [e for f in files for e in check(f)]
    for e in errors:
        print(f"error: {e}", file=sys.stderr)
    if not errors:
        print(f"layouts OK: {len(files)} files")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
