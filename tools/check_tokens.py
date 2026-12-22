#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks that the brand colour files agree with brand/tokens.json, the source of truth.

- brand/tokens/tokens.css must define --faina-<name> (camelCase -> kebab-case) for every
  colour, with the same value, and no other colour variables.
- brand/tokens/faina_colors.h must define faina::color::<name> = 0xRRGGBBFF for every
  colour, with the same value, and no other constants.
- Every severity in tokens.json must use a value from the colour palette.

Usage: check_tokens.py [--brand DIR]. Exits 1 on any mismatch.
"""
import argparse
import json
import os
import re
import sys

HEX = re.compile(r"^#[0-9A-Fa-f]{6}$")
CSS_VAR = re.compile(r"--faina-([a-z0-9-]+)\s*:\s*([^;]+);")
CPP_CONST = re.compile(r"inline\s+constexpr\s+std::uint32_t\s+(\w+)\s*=\s*0x([0-9A-Fa-f]{8})\s*;")


def kebab(name):
    return re.sub(r"[A-Z]", lambda m: "-" + m.group(0).lower(), name)


def check(brand):
    """Returns a list of error strings (empty if everything agrees)."""
    errors = []
    paths = {k: os.path.join(brand, p) for k, p in
             (("json", "tokens.json"), ("css", "tokens/tokens.css"), ("h", "tokens/faina_colors.h"))}
    try:
        with open(paths["json"], encoding="utf-8") as f:
            tokens = json.load(f)
        with open(paths["css"], encoding="utf-8") as f:
            css = f.read()
        with open(paths["h"], encoding="utf-8") as f:
            header = f.read()
    except (OSError, ValueError) as e:
        return [str(e)]

    colors = tokens.get("color")
    if not isinstance(colors, dict) or not colors:
        return [f"{paths['json']}: 'color' must be a non-empty object"]
    want = {}
    for name, value in colors.items():
        if not isinstance(value, str) or not HEX.match(value):
            errors.append(f"{paths['json']}: color.{name} is not #RRGGBB: {value!r}")
        else:
            want[name] = value.upper()

    palette = set(want.values())
    for name, value in (tokens.get("severity") or {}).items():
        if not isinstance(value, str) or value.upper() not in palette:
            errors.append(f"{paths['json']}: severity.{name} = {value!r} is not a palette colour")

    css_colors = {n: v.strip() for n, v in CSS_VAR.findall(css) if v.strip().startswith("#")}
    for name, value in want.items():
        got = css_colors.pop(kebab(name), None)
        if got is None:
            errors.append(f"{paths['css']}: missing --faina-{kebab(name)} (color.{name})")
        elif got.upper() != value:
            errors.append(f"{paths['css']}: --faina-{kebab(name)} is {got}, tokens.json has {value}")
    for extra in sorted(css_colors):
        errors.append(f"{paths['css']}: --faina-{extra} is not in tokens.json")

    consts = dict(CPP_CONST.findall(header))
    for name, value in want.items():
        got = consts.pop(name, None)
        if got is None:
            errors.append(f"{paths['h']}: missing faina::color::{name}")
        elif got.upper() != value[1:] + "FF":
            errors.append(f"{paths['h']}: {name} is 0x{got}, tokens.json has {value} (expected 0x{value[1:]}FF)")
    for extra in sorted(consts):
        errors.append(f"{paths['h']}: {extra} is not in tokens.json")
    return errors


def main(argv=None):
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    ap = argparse.ArgumentParser(description="Check brand colour tokens.")
    ap.add_argument("--brand", default=os.path.join(root, "brand"))
    a = ap.parse_args(argv)
    errors = check(a.brand)
    github = os.environ.get("GITHUB_ACTIONS") == "true"
    for e in errors:
        print(f"::error::{e}" if github else f"ERROR: {e}")
    if not errors:
        print("Colour tokens agree: tokens.json, tokens.css, faina_colors.h.")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
