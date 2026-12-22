# SPDX-License-Identifier: GPL-3.0-or-later
"""Output folder for a rebuild. It must be outside brand/: the build wipes it first."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
BRAND = os.path.dirname(HERE)
B = os.path.abspath(os.environ.get('FAINA_BRAND_OUT', ''))
if not os.environ.get('FAINA_BRAND_OUT'):
    sys.exit('Set FAINA_BRAND_OUT to an empty folder outside brand/ (all.sh does it).')
if B == BRAND or B.startswith(BRAND + os.sep) or BRAND.startswith(B + os.sep):
    sys.exit(f'Refusing to write into or above the approved files: {B}')
MARK = os.path.join(B, '.faina-brand-out')
if os.path.isdir(B) and os.listdir(B) and not os.path.exists(MARK):
    sys.exit(f'{B} is not empty and was not made by this build: pick an empty folder.')
