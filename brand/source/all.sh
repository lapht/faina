#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Rebuilds every brand asset into OUT, an empty folder outside brand/.
# Never point it at brand/ itself: the approved files are not regenerated in place.
# Needs python3 with requirements.txt and node with package.json installed (see README.md).
# Fonts are read from brand/fonts.
set -e
[ -n "$1" ] || { echo "usage: $0 OUT_DIR" >&2; exit 2; }
mkdir -p "$1"
OUT=$(cd "$1" && pwd)
cd "$(dirname "$0")"
export FAINA_BRAND_OUT="$OUT"
python3 build.py; python3 screens.py; python3 social.py
for l in it en; do node shot.js "$OUT/screens/screens.html?l=$l" "$OUT/screens/$l" 1280 720 section; done
node shot.js "$OUT/social/_s.html" "$OUT/social" 1280 640 section
node shot.js "$OUT/_icon/icon.html" "$OUT/_icon" 1024 1024 section
python3 -c "
import sys
from PIL import Image
o=sys.argv[1]
i=Image.open(o+'/_icon/icon.png').convert('RGB'); i.resize((256,256),1).save(o+'/logo/icon-256.jpg',quality=95,subsampling=0); i.resize((512,512),1).save(o+'/logo/icon-512.png')" "$OUT"
rm -rf "$OUT"/social/_* "$OUT/_icon"
cp screens.html shot.js all.sh requirements.txt package.json README.md "$OUT/source/"
cp ../BRAND.md "$OUT/BRAND.md"
