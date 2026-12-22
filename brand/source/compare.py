# SPDX-License-Identifier: GPL-3.0-or-later
"""Compares a rebuild (all.sh OUT) with the approved files in brand/.

Raster images are compared pixel by pixel, every frame. SVG files are compared after
ignoring the Content Credentials (C2PA) manifest that the approved files carry and a
rebuild does not; the approved files themselves are only read, never changed.
Usage: python3 compare.py OUT_DIR
"""
import os, re, sys
from PIL import Image, ImageChops

HERE = os.path.dirname(os.path.abspath(__file__))
BRAND = os.path.dirname(HERE)
SKIP = ('source/', 'LICENSE', 'README.md')
C2PA = re.compile(rb'<metadata><c2pa:manifest>.*?</c2pa:manifest></metadata>|\sxmlns:c2pa="[^"]*"', re.S)


def same_pixels(a, b):
    ia, ib = Image.open(a), Image.open(b)
    n = getattr(ia, 'n_frames', 1)
    if n != getattr(ib, 'n_frames', 1):
        return False
    for k in range(n):
        ia.seek(k); ib.seek(k)
        x, y = ia.convert('RGBA'), ib.convert('RGBA')
        if x.size != y.size or ImageChops.difference(x, y).getbbox():
            return False
    return True


def main(out):
    counts, bad = {'bytes': 0, 'pixels': 0, 'svg': 0}, []
    for root, _, files in os.walk(BRAND):
        for f in files:
            rel = os.path.relpath(os.path.join(root, f), BRAND).replace(os.sep, '/')
            if rel.startswith(SKIP) or '/node_modules/' in rel or '/.venv/' in rel:
                continue
            a, b = os.path.join(BRAND, rel), os.path.join(out, rel)
            if not os.path.exists(b):
                bad.append(f'missing  {rel}'); continue
            da, db = open(a, 'rb').read(), open(b, 'rb').read()
            if da == db:
                counts['bytes'] += 1
            elif rel.endswith(('.png', '.jpg', '.gif')) and same_pixels(a, b):
                counts['pixels'] += 1
            elif rel.endswith('.svg') and C2PA.sub(b'', da) == db:
                counts['svg'] += 1
            else:
                bad.append(f'differs  {rel}')
    print(f"identical bytes: {counts['bytes']}, identical pixels: {counts['pixels']}, "
          f"identical SVG apart from C2PA: {counts['svg']}, different: {len(bad)}")
    for line in bad:
        print('  ' + line)
    return 1 if bad else 0


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.exit(main(os.path.abspath(sys.argv[1])))
