#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reads the asset section of a Switch homebrew .nro: icon, NACP, romfs file list.

    nro_assets.py FILE.nro [--icon OUT.jpg] [--list]
                  [--expect-icon FILE] [--expect-romfs PATH ...] [--expect-romfs-file PATH=FILE ...]

Exits 1 if an expectation fails. Formats follow switchbrew.org (NRO, Homebrew assets, RomFS).
"""
import argparse
import struct
import sys

NONE = 0xFFFFFFFF


class FormatError(Exception):
    pass


def assets(nro):
    """Returns {'icon': bytes, 'nacp': bytes, 'romfs': bytes} from an .nro image."""
    if len(nro) < 0x80 or nro[0x10:0x14] != b'NRO0':
        raise FormatError('not an NRO file')
    size = struct.unpack_from('<I', nro, 0x18)[0]
    if nro[size:size + 4] != b'ASET':
        raise FormatError('no asset section')
    out = {}
    for i, name in enumerate(('icon', 'nacp', 'romfs')):
        off, length = struct.unpack_from('<QQ', nro, size + 8 + 16 * i)
        start = size + off
        if start + length > len(nro):
            raise FormatError(f'{name} is out of bounds')
        out[name] = nro[start:start + length]
    return out


def nacp_fields(nacp):
    """Returns (name, author, display version) of the first language of a NACP."""
    if len(nacp) < 0x3070:
        raise FormatError('NACP too small')
    text = lambda b: b.split(b'\0', 1)[0].decode('utf-8')
    return text(nacp[0:0x200]), text(nacp[0x200:0x300]), text(nacp[0x3060:0x3070])


def romfs_files(romfs):
    """Returns {path: bytes} for every file in a RomFS image."""
    if len(romfs) < 0x50:
        raise FormatError('romfs too small')
    h = struct.unpack_from('<10Q', romfs, 0)
    dir_meta, file_meta, data = h[3], h[7], h[9]

    def name(base, off, head):
        n = struct.unpack_from('<I', romfs, base + off + head - 4)[0]
        return romfs[base + off + head:base + off + head + n].decode('utf-8')

    files, seen = {}, set()

    def walk(doff, prefix):
        if doff in seen:
            raise FormatError('romfs directory loop')
        seen.add(doff)
        _, _, child_dir, child_file, _, _ = struct.unpack_from('<6I', romfs, dir_meta + doff)
        f = child_file
        while f != NONE:
            _, sibling, foff, fsize, _, _ = struct.unpack_from('<IIQQII', romfs, file_meta + f)
            start = data + foff
            files[prefix + name(file_meta, f, 0x20)] = romfs[start:start + fsize]
            f = sibling
        d = child_dir
        while d != NONE:
            sibling = struct.unpack_from('<I', romfs, dir_meta + d + 4)[0]
            walk(d, prefix + name(dir_meta, d, 0x18) + '/')
            d = sibling

    walk(0, '')
    return files


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('nro')
    ap.add_argument('--icon', help='write the icon to this file')
    ap.add_argument('--list', action='store_true', help='list romfs files')
    ap.add_argument('--nacp', action='store_true', help='print the NACP name, author and version')
    ap.add_argument('--expect-version', help='fail unless the NACP display version equals this')
    ap.add_argument('--expect-icon', help='fail unless the icon equals this file')
    ap.add_argument('--expect-romfs', nargs='*', default=[], help='paths that must be in the romfs')
    ap.add_argument('--expect-romfs-file', nargs='*', default=[], metavar='PATH=FILE',
                    help='romfs paths that must equal a local file')
    a = ap.parse_args(argv)
    try:
        with open(a.nro, 'rb') as fh:
            parts = assets(fh.read())
        files = romfs_files(parts['romfs']) if parts['romfs'] else {}
        nacp = nacp_fields(parts['nacp']) if a.nacp or a.expect_version is not None else None
    except (FormatError, struct.error, UnicodeDecodeError) as e:
        print(f'error: {a.nro}: {e}', file=sys.stderr)
        return 1
    if a.icon:
        with open(a.icon, 'wb') as fh:
            fh.write(parts['icon'])
    if a.list:
        for p in sorted(files):
            print(f'{len(files[p]):9d}  {p}')
    if a.nacp:
        print(f'NACP: name "{nacp[0]}", author "{nacp[1]}", version "{nacp[2]}"')
    ok = True
    if a.expect_version is not None and nacp[2] != a.expect_version:
        print(f'error: NACP version is "{nacp[2]}", expected "{a.expect_version}"', file=sys.stderr)
        ok = False
    if a.expect_icon:
        with open(a.expect_icon, 'rb') as fh:
            want = fh.read()
        if parts['icon'] != want:
            print(f'error: the .nro icon ({len(parts["icon"])} bytes) differs from {a.expect_icon}', file=sys.stderr)
            ok = False
        else:
            print(f'icon matches {a.expect_icon} ({len(want)} bytes)')
    for p in a.expect_romfs:
        if p not in files:
            print(f'error: romfs has no {p}', file=sys.stderr)
            ok = False
    for spec in a.expect_romfs_file:
        p, _, local = spec.partition('=')
        with open(local, 'rb') as fh:
            if files.get(p) != fh.read():
                print(f'error: romfs {p} differs from {local}', file=sys.stderr)
                ok = False
    if ok and a.expect_version is not None:
        print(f'NACP version {nacp[2]}')
    if ok and (a.expect_romfs or a.expect_romfs_file):
        print(f'romfs: {len(a.expect_romfs) + len(a.expect_romfs_file)} expected files present ({len(files)} in total)')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
