# SPDX-License-Identifier: GPL-3.0-or-later
import json,os,subprocess,icons,logo
from out import B,HERE
g,w,h=logo.word(u=4)
t=open(os.path.join(HERE,'screens.html')).read().replace('__ICONS__',json.dumps({k:icons.svg(a,k) for k,a in icons.IC.items()})).replace('__WORD__',logo.wrap(w,h,g))
os.makedirs(f'{B}/screens',exist_ok=True); open(f'{B}/screens/screens.html','w').write(t)
