#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fails if a font that is not Faina's own reaches the repository, the .nro romfs or
the SD-card zip.

borealis ships Nintendo's and Morisawa's proprietary fonts (resources/font/
switch_font.ttf, switch_icons.ttf). Faina uses only brand/fonts/ (SIL OFL); on the
console other scripts come from the system's shared fonts, read at run time.

Rules: every font file (.ttf .otf .ttc .bfttf .woff .woff2) must be byte-identical to
a font in brand/fonts/, and no path may contain "switch_font" or "switch_icons".

Usage:
  check_fonts.py --repo                  tracked files (git ls-files)
  check_fonts.py --nro build/switch/faina.nro
  check_fonts.py --zip dist/faina-sd.zip (checks every file and each .nro inside)
"""
import argparse
import hashlib
import io
import os
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nro_assets  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FONT_EXT = (".ttf", ".otf", ".ttc", ".bfttf", ".woff", ".woff2")
FORBIDDEN_NAMES = ("switch_font", "switch_icons")


def allowed_hashes(root=ROOT):
    d = os.path.join(root, "brand", "fonts")
    out = {}
    for n in sorted(os.listdir(d)):
        if n.lower().endswith(FONT_EXT):
            with open(os.path.join(d, n), "rb") as f:
                out[hashlib.sha256(f.read()).hexdigest()] = n
    return out


def check_items(items, allowed, where):
    """items: iterable of (path, bytes or None). Returns a list of problems."""
    problems = []
    for path, data in items:
        low = path.lower()
        if any(n in low for n in FORBIDDEN_NAMES):
            problems.append(f"{where}: {path}: proprietary borealis font name")
            continue
        if low.endswith(FONT_EXT):
            if data is None or hashlib.sha256(data).hexdigest() not in allowed:
                problems.append(f"{where}: {path}: font that is not one of brand/fonts/")
    return problems


def nro_items(blob):
    romfs = nro_assets.assets(blob)["romfs"]
    return list(nro_assets.romfs_files(romfs).items()) if romfs else []  # no romfs: no fonts


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--repo", action="store_true")
    ap.add_argument("--nro", action="append", default=[])
    ap.add_argument("--zip", action="append", default=[])
    args = ap.parse_args(argv)
    allowed = allowed_hashes()
    problems = []
    checked = 0
    if args.repo:
        files = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True).stdout.split(b"\0")
        items = []
        for f in filter(None, files):
            p = f.decode()
            data = None
            if p.lower().endswith(FONT_EXT):
                with open(os.path.join(ROOT, p), "rb") as fh:
                    data = fh.read()
            items.append((p, data))
        checked += len(items)
        problems += check_items(items, allowed, "repository")
    for n in args.nro:
        with open(n, "rb") as f:
            items = nro_items(f.read())
        checked += len(items)
        problems += check_items(items, allowed, n)
    for z in args.zip:
        with zipfile.ZipFile(z) as zf:
            items = [(i.filename, zf.read(i)) for i in zf.infolist() if not i.is_dir()]
        checked += len(items)
        problems += check_items(items, allowed, z)
        for path, data in items:
            if path.endswith(".nro"):
                inner = nro_items(data)
                checked += len(inner)
                problems += check_items(inner, allowed, f"{z}:{path}")
    for p in problems:
        print(f"::error::{p}")
    if problems:
        return 1
    print(f"fonts OK: {checked} files checked, only brand/fonts ({len(allowed)} fonts allowed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
