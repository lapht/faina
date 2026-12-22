# SPDX-License-Identifier: GPL-3.0-or-later
import logo,os
from out import B
from PIL import Image
os.makedirs(f'{B}/_icon',exist_ok=True); open(f'{B}/_icon/icon.html','w').write(f'<body style="margin:0"><section id="icon" style="width:1024px;height:1024px;background:#12101C;display:grid;place-items:center"><div style="width:800px">{logo.wrap(64,64,logo.mark())}</div></section>')
g,w,h=logo.word(u=4)
open(f'{B}/social/_s.html','w').write(f'''<style>@font-face{{font-family:S;src:url(../fonts/SofiaSans-SemiBold.ttf)}}</style><body style="margin:0"><section id="social-preview" style="width:1280px;height:640px;background:url(_bg.png);image-rendering:pixelated;position:relative;color:#F4E9D8;font:44px/1.2 S"><div style="position:absolute;left:80px;top:72px;width:440px">{logo.wrap(w,h,g)}</div><div style="position:absolute;left:80px;top:262px">Sniff. Learn. Defend.</div></section>''')
