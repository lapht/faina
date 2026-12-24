# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/nro_assets.py on a small hand-built .nro (layout from switchbrew.org)."""
import os
import struct
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import nro_assets  # noqa: E402

NONE = 0xFFFFFFFF


def pad4(b):
    return b + b"\0" * (-len(b) % 4)


def romfs():
    # root/ -> x, brand/ -> a.txt
    dirs = struct.pack("<6I", 0, NONE, 0x18, 0, NONE, 0)
    dirs += struct.pack("<6I", 0, NONE, NONE, 0x24, NONE, 5) + pad4(b"brand")
    files = struct.pack("<IIQQII", 0, NONE, 0, 1, NONE, 1) + pad4(b"x")
    files += struct.pack("<IIQQII", 0x18, NONE, 1, 3, NONE, 5) + pad4(b"a.txt")
    data = b"Xabc"
    dmeta = 0x50
    fmeta = dmeta + len(dirs)
    doff = fmeta + len(files)
    header = struct.pack("<10Q", 0x50, 0, 0, dmeta, len(dirs), 0, 0, fmeta, len(files), doff)
    return header + dirs + files + data


def nacp(name=b"Faina", author=b"Faina contributors", version=b"0.2.0"):
    out = bytearray(0x4000)
    out[0:len(name)] = name
    out[0x200:0x200 + len(author)] = author
    out[0x3060:0x3060 + len(version)] = version
    return bytes(out)


def nro(icon=b"\xff\xd8icon", rom=None, control=b"N" * 8):
    rom = romfs() if rom is None else rom
    head = bytearray(0x80)
    head[0x10:0x14] = b"NRO0"
    struct.pack_into("<I", head, 0x18, 0x80)
    off = 0x38
    aset = b"ASET" + struct.pack("<I", 0)
    for part in (icon, control, rom):
        aset += struct.pack("<QQ", off, len(part))
        off += len(part)
    return bytes(head) + aset + icon + control + rom


class NroAssetsTest(unittest.TestCase):
    def test_reads_icon_and_romfs(self):
        parts = nro_assets.assets(nro())
        self.assertEqual(parts["icon"], b"\xff\xd8icon")
        self.assertEqual(nro_assets.romfs_files(parts["romfs"]), {"x": b"X", "brand/a.txt": b"abc"})

    def test_rejects_other_files(self):
        with self.assertRaises(nro_assets.FormatError):
            nro_assets.assets(b"\0" * 0x100)

    def test_command_line_expectations(self):
        with tempfile.TemporaryDirectory() as tmp:
            path, icon = os.path.join(tmp, "a.nro"), os.path.join(tmp, "icon.jpg")
            with open(path, "wb") as f:
                f.write(nro())
            with open(icon, "wb") as f:
                f.write(b"\xff\xd8icon")
            self.assertEqual(nro_assets.main([path, "--expect-icon", icon, "--expect-romfs", "brand/a.txt"]), 0)
            self.assertEqual(nro_assets.main([path, "--expect-romfs", "brand/missing"]), 1)
            with open(icon, "wb") as f:
                f.write(b"other")
            self.assertEqual(nro_assets.main([path, "--expect-icon", icon]), 1)

    def test_nacp_version(self):
        self.assertEqual(nro_assets.nacp_fields(nacp()), ("Faina", "Faina contributors", "0.2.0"))
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "a.nro")
            with open(path, "wb") as f:
                f.write(nro(control=nacp(), rom=b""))  # no romfs, as in the USB spike
            self.assertEqual(nro_assets.main([path, "--nacp", "--expect-version", "0.2.0"]), 0)
            self.assertEqual(nro_assets.main([path, "--expect-version", "0.2.0-alpha.2"]), 1)


if __name__ == "__main__":
    unittest.main()
