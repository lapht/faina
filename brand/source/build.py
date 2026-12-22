# SPDX-License-Identifier: GPL-3.0-or-later
import os,json,shutil,subprocess
from out import B,HERE,BRAND,MARK
from px import *; import mascot,body,icons,logo,logo16,scene
shutil.rmtree(B,ignore_errors=True); os.makedirs(B); open(MARK,'w').close()
for d in 'logo mascot/svg mascot/png mascot/anim icons/svg icons/png icons/png-accent-only fonts tokens scenes screens/it screens/en social source'.split():
    if d!='icons/png-accent-only': os.makedirs(f'{B}/{d}')
W=lambda p,t: open(f'{B}/{p}','w').write(t)
# logos
N,C,A='#12101C','#F4E9D8','#FFB020'
W('logo/mark.svg',logo.wrap(64,64,logo.mark())); W('logo/mark-on-light.svg',logo.wrap(64,64,logo.mark(N,A,C)))
hole=logo.mark('#fff','#fff','#000')
for n,c in (('dark',N),('light',C)):
    # one-colour: eyes and keyhole are real holes, snout separated by a gap
    gap='<path fill="none" stroke="#000" stroke-width="1.8" stroke-linejoin="round" d="M22 47.5 25 40 32 27 39 40 42 47.5"/>'
    W(f'logo/mark-mono-{n}.svg',logo.wrap(64,64,f'<mask id="m" maskUnits="userSpaceOnUse" x="0" y="0" width="64" height="64">{hole}{gap}</mask><path fill="{c}" mask="url(#m)" d="M0 0h64v64H0z"/>'))
W('logo/lockup.svg',logo.lockup()); W('logo/lockup-on-light.svg',logo.lockup(word=N,dot='#C9781A',head=N,snout=A,ink=C))
g,w,h=logo.word(u=4); W('logo/wordmark.svg',logo.wrap(w,h,g))
W('logo/favicon-16.svg',logo16.svg()); logo16.im().save(f'{B}/logo/favicon-16.png'); logo16.im().resize((32,32),0).save(f'{B}/logo/favicon-32.png')
# mascot
frames={}
for n in mascot.ORDER:
    frames[n]=mascot.face(n).a
    if n in('idle','smirk','study'): frames[n+'-blink']=mascot.face(n,blink=True).a
for i in range(6): frames[f'run-{i}']=body.run(i).a
frames['stand-0']=body.stand(0).a; frames['stand-1']=body.stand(1).a
frames['curl-0']=body.curl(0).a; frames['curl-1']=body.curl(1).a
for n,a in frames.items():
    W(f'mascot/svg/{n}.svg',svg(a,f'Faina, {n}')); img(a).save(f'{B}/mascot/png/{n}.png')
# atlas
CW=512; x=y=rh=0; pos={}
for n,a in sorted(frames.items(),key=lambda t:-t[1].shape[0]):
    h,w=a.shape
    if x+w>CW: x=0;y+=rh+2;rh=0
    pos[n]=dict(x=x,y=y,w=w,h=h); x+=w+2; rh=max(rh,h)
sheet=Image.new('RGBA',(CW,y+rh))
for n,p in pos.items(): sheet.paste(img(frames[n]),(p['x'],p['y']))
sheet.save(f'{B}/mascot/atlas.png')
W('mascot/atlas.json',json.dumps(dict(image='atlas.png',filter='nearest',frames=pos,animations=dict(
  run=dict(frames=[f'run-{i}' for i in range(6)],ms=80,loop=True),stand=dict(frames=['stand-0','stand-1'],ms=600,loop=True),
  curl=dict(frames=['curl-0','curl-1'],ms=900,loop=True),blink=dict(frames=['idle','idle-blink','idle'],ms=120,loop=False))),indent=1))
def gif(n,fs,ms,s=4):
    P=[]
    for f in fs:
        i=img(frames[f],s,'#12101C').convert('RGB').quantize(32,dither=0); P.append(i)
    P[0].save(f'{B}/mascot/anim/{n}.gif',save_all=True,append_images=P[1:],duration=ms,loop=0)
st=Image.new('RGBA',(116*6,48)); [st.paste(img(frames[f'run-{i}']),(116*i,0)) for i in range(6)]; st.save(f'{B}/mascot/anim/run-strip.png')
gif('run',[f'run-{i}' for i in range(6)],80); gif('curl',['curl-0','curl-1'],900); gif('blink',['idle']*1+['idle-blink','idle'],[2200,130,400])
# icons
for n,a in icons.IC.items():
    W(f'icons/svg/{n}.svg',icons.svg(a,n))
    im=Image.new('RGBA',(16,16)); 
    for yy in range(16):
        for xx in range(16):
            if a[yy,xx]: im.putpixel((xx,yy),(244,233,216,255) if a[yy,xx]==1 else (255,176,32,255))
    im.save(f'{B}/icons/png/{n}.png')
ns=list(icons.IC); cols=8; st=Image.new('RGBA',(cols*18,-(-len(ns)//cols)*18)); m={}
for i,n in enumerate(ns): q=((i%cols)*18,(i//cols)*18); st.paste(Image.open(f'{B}/icons/png/{n}.png'),q); m[n]=dict(x=q[0],y=q[1],w=16,h=16)
st.save(f'{B}/icons/atlas.png'); W('icons/atlas.json',json.dumps(dict(image='atlas.png',filter='nearest',frames=m),indent=1))
# scenes
img(scene.scene(320,100,body.run(0),92,moon=(.8,.28)).a,4).convert('RGB').save(f'{B}/scenes/rooftops-wide.png')
img(scene.scene(128,112,body.stand(0),10,moon=(.78,.2),ridge=88).a,4).convert('RGB').save(f'{B}/scenes/rooftops-home.png')
img(scene.scene(320,180,None,seed=11,moon=(.16,.22),ridge=160).a,4).convert('RGB').save(f'{B}/scenes/rooftops-empty.png')
ic0=img(scene.scene(320,160,body.run(0),182,moon=(.88,.24),ridge=138).a,4).convert('RGB'); ic0.save(f'{B}/social/_bg.png')
# fonts, sources
F=os.path.join(BRAND,'fonts')
for f in os.listdir(F):
    if f not in('S.ttf','M.ttf'): shutil.copy(f'{F}/{f}',f'{B}/fonts/')
for f in ('px','mascot','body','scene','icons','logo','logo16','build','screens','social','out'): shutil.copy(os.path.join(HERE,f'{f}.py'),f'{B}/source/')
# tokens
T=dict(color=dict(night='#12101C',surface='#1D1930',raised='#2A2540',line='#4B4470',cream='#F4E9D8',muted='#B3AAD0',amber='#FFB020',amberDeep='#C9781A',mint='#3DDC97',coral='#FF5C5C'),
 severity=dict(ok='#3DDC97',info='#B3AAD0',warning='#FFB020',risk='#FF5C5C'),
 font=dict(ui='SofiaSans',mono='JetBrainsMono',sizes720p=dict(title=40,heading=30,body=24,small=20)),
 space=[4,8,12,16,24,32,48],pixel=4)
W('tokens.json',json.dumps(T,indent=1))
css=lambda k: ''.join('-'+c.lower() if c.isupper() else c for c in k)
W('tokens/tokens.css',':root{\n'+''.join(f'  --faina-{css(k)}: {v};\n' for k,v in T['color'].items())+'  --faina-font-ui: "Sofia Sans", system-ui, sans-serif;\n  --faina-font-mono: "JetBrains Mono", ui-monospace, monospace;\n  --faina-pixel: 4px;\n}\n')
W('tokens/faina_colors.h','// Faina palette, 0xRRGGBBAA\n#pragma once\n#include <cstdint>\nnamespace faina::color {\n'+''.join(f'inline constexpr std::uint32_t {k} = 0x{v[1:]}FF;\n' for k,v in T['color'].items())+'}\n')
def lum(c):
    v=[int(c[i:i+2],16)/255 for i in(1,3,5)]; v=[x/12.92 if x<=.03928 else((x+.055)/1.055)**2.4 for x in v]; return .2126*v[0]+.7152*v[1]+.0722*v[2]
c=T['color']
for k in('cream','muted','amber','mint','coral'): print(k,[round((lum(c[k])+.05)/(lum(c[b])+.05),1) for b in('night','surface','raised')])
