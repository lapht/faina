#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks a GNU ld link map (-Map=...) of the Switch build.

Fails if any input file comes from the devkitPro portlibs mbedTLS (2.28), so the
.nro links exactly one mbedTLS: the 3.6 LTS built from the pinned tarball
(docs/decisions/0014-mbedtls-36-on-switch.md). It also fails when the pinned
build is missing, and lists every archive that contributed members.

Usage: check_link_map.py build/switch/faina.map
"""
import argparse
import re
import sys

PORTLIBS_MBEDTLS = re.compile(r"portlibs/[^/\s]+/lib/libmbed(tls|x509|crypto)\.a")
OWN_MBEDTLS = re.compile(r"_deps/mbedtls-build/library/libmbedcrypto\.a")
MEMBER = re.compile(r"^(\S+\.a)\(([^)]+)\)")


def inputs(text):
    """Returns (loaded files, archives that contributed members)."""
    loaded, archives = [], set()
    in_members = False
    for line in text.splitlines():
        if line.startswith("Archive member included"):
            in_members = True
            continue
        if line.startswith(("Discarded input sections", "Memory Configuration", "Linker script")):
            in_members = False
        if in_members:
            m = MEMBER.match(line)
            if m:
                archives.add(m.group(1))
        if line.startswith("LOAD "):
            loaded.append(line[5:].strip())
    return loaded, archives


def check(text):
    loaded, archives = inputs(text)
    errors = []
    for path in sorted(set(loaded) | archives):
        if PORTLIBS_MBEDTLS.search(path):
            errors.append(f"links the devkitPro portlibs mbedTLS: {path}")
    if not any(OWN_MBEDTLS.search(a) for a in archives):
        errors.append("the pinned mbedTLS build (_deps/mbedtls-build) contributed nothing")
    return errors, sorted(archives)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("map")
    args = ap.parse_args(argv)
    with open(args.map, encoding="utf-8", errors="replace") as f:
        errors, archives = check(f.read())
    for a in archives:
        print(f"archive used: {a}")
    for e in errors:
        print(f"::error::{e}")
    if errors:
        return 1
    print("link map OK: one mbedTLS, built from the pinned sources")
    return 0


if __name__ == "__main__":
    sys.exit(main())
