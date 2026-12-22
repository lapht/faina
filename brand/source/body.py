# SPDX-License-Identifier: GPL-3.0-or-later
"""Side-view Faina: bounding run (loader), idle stand and curled sleep."""
from px import *
def head(g,x,y,eye='open'):
    """head in profile, facing right; x,y = back of the skull"""
    far=g.ell(x+8,y-6,2.4,3); g.put(far,'fur0')
    h=g.poly([(x-3,y-3),(x+1,y-6),(x+6,y-7),(x+11,y-5),(x+15,y-1.5),(x+20,y+1),(x+21,y+3),(x+19,y+5),(x+13,y+6),(x+6,y+7),(x,y+6),(x-4,y+2)])
    shaded(g,h,'fur0','fur1','fur2',1,2,0,1)
    mz=g.poly([(x+13,y+1),(x+20,y+1),(x+21,y+3),(x+19,y+5),(x+12,y+6)]); g.put(mz&h,'cream1')
    g.put(g.rect(x+13,y+5,x+18,y+5)&h,'cream0')
    g.put(g.rect(x+19,y,x+21,y+2),'nose1'); g.put(g.rect(x+20,y+2,x+21,y+2),'nose0')
    er=g.ell(x+2,y-7,3.7,4.1); g.put(er,'cream1'); g.put(g.ell(x+2.6,y-6,2.5,3),'fur0')
    if eye=='open': g.put(g.rect(x+9,y-2,x+12,y+0),'out'); g.put(g.rect(x+9,y-1,x+10,y+0),'amber1'); g.put(g.rect(x+9,y-1,x+9,y-1),'white')
    else: g.put(g.rect(x+9,y,x+12,y),'out')
def leg(g,x,y,fx,fy,back=False,far=False):
    c=('fur0','fur0','fur0') if far else ('fur0','fur1','fur1')
    kx=(x+fx)/2+(-2.5 if back else 1.5); ky=(y+fy)/2
    m=g.chain([(x,y),(kx,ky),(fx,fy)],[4.4 if back else 3.2,2.6,1.7])|g.ell(fx+1.2,fy+.3,2.8,1.6)
    shaded(g,m,*c,1,0,0,0)
def beast(g,spine,rad,tail,legs,hx,hy,eye='open'):
    for l in legs[2:]: leg(g,*l,far=True)
    t=g.chain(tail,[2.4,4.2,4.8,3.6,1.2]); shaded(g,t,'fur0','fur0','fur1',1,1,0,1)
    b=g.chain(spine,rad); shaded(g,b,'fur0','fur1','fur2',1,3,0,1)
    for l in legs[:2]: leg(g,*l)
    # throat patch runs from chin to chest
    x,y=spine[-1]; bib=g.chain([(hx+7,hy+6),(x+3,y+3),(x+1,y+7)],[3.2,3.4,2.4]); g.put(bib&grow(b),'cream1')
    head(g,hx,hy,eye)
def run(f):
    g=G(116,48); p=f/6*2*math.pi
    ext=math.cos(p)               # 1 = stretched, -1 = gathered
    air=max(0,math.sin(p*1))*3+ (1.5 if abs(ext)>.9 else 0)
    cx=57; half=15+4.5*ext; arch=5.5-5.5*ext
    y=27-air
    sp=[(cx-half,y+1),(cx-half*.45,y-arch*.8),(cx+half*.3,y-arch*.7),(cx+half*.85,y),(cx+half+5,y-3)]
    tail=[(cx-half-3,y),(cx-half-11,y-2-2*ext),(cx-half-20,y-1-3*ext),(cx-half-28,y+2-4*ext),(cx-half-34,y+3-5*ext)]
    gr=43-air*.7
    fr=12*ext; legs=[(cx-half+1,y+4,cx-half+1-fr*1.0+4,gr-(2 if ext>.4 else 0),True),(cx+half,y+5,cx+half+fr*1.1,gr-(3 if ext>.4 else 0)),
        (cx-half+4,y+4,cx-half+6-fr*.8+3,gr-1,True),(cx+half+2,y+4,cx+half+5+fr*.9,gr-1-(3 if ext>.4 else 0))]
    beast(g,sp,[7,6.6,6.4,6.2,5],tail,legs,int(round(cx+half+9)),int(round(y-7)))
    outline(g); return g
def stand(f=0):
    g=G(112,48); y=26; d=f
    sp=[(34,y+1),(44,y-1),(56,y+1),(68,y),(73,y-5)]
    tail=[(31,y+1),(24,y+6),(15,y+9),(8,y+7-d),(3,y+2-2*d)]
    beast(g,sp,[7.4,6.7,6.6,6.6,5],tail,[(34,y+5,32,43,True),(68,y+5,68,43),(39,y+4,40,42,True),(73,y+4,75,42)],78,y-10+(f==1))
    outline(g); return g
def curl(f=0):
    g=G(64,46); b=0.6*f
    m=g.ell(32,27-b/2,23,12.5+b); shaded(g,m,'fur0','fur1','fur2',2,4,0,1)
    # inner fold and tail wrapped around the front
    g.put(g.chain([(24,19),(36,17.5),(47,21)],[.6,.6,.6]),'fur0')
    t=g.chain([(52,25),(50,34),(38,38),(26,38),(16,36)],[3.5,4.8,4.4,3.8,1.6]); shaded(g,t,'fur0','fur0','fur1',1,1,0,1)
    x,y=17,28
    h=g.poly([(x-4,y-2),(x+1,y-6),(x+8,y-6),(x+13,y-2),(x+18,y+2),(x+19,y+5),(x+15,y+7),(x+4,y+7),(x-3,y+4)])
    shaded(g,grow(h),'out','out','out'); shaded(g,h,'fur0','fur1','fur2',1,2,0,1)
    g.put(h&(g.yy>=y-2)&(g.yy<y+3)&(g.xx<x+11),'fur1')
    g.put(g.poly([(x+11,y+2),(x+18,y+2),(x+19,y+5),(x+15,y+7),(x+9,y+7)]),'cream1'); g.put(g.rect(x+17,y+2,x+19,y+3),'nose1')
    for ex in (0,8):
        e=g.ell(x+ex*.8+1,y-7,2.9,3)&(g.yy<y-4); g.put(grow(e)&(g.yy<y-5),'out'); g.put(e,'fur2'); g.put(g.rect(int(x+ex*.8+1),y-7,int(x+ex*.8+2),y-5),'fur0')
    g.put(g.rect(x+7,y+1,x+10,y+1)|g.rect(x+6,y,x+6,y),'out')
    outline(g)
    zz=[(46,6),(51,2)][f%2:f%2+1]
    for zx,zy in zz: g.art(zx,zy,['cccc','..c.','.c..','cccc'],{'c':'violet2'})
    return g
if __name__=='__main__':
    from mascot import face
    W=Image.new('RGBA',(1400,1000),'#2A2540')
    for i in range(6): W.alpha_composite(img(run(i).a,4),((i%3)*460,(i//3)*200))
    W.alpha_composite(img(stand().a,4),(0,400)); W.alpha_composite(img(curl().a,5),(480,400)); W.alpha_composite(img(stand().a,2),(900,420))
    for i,n in enumerate(['idle','smirk','alert','study']): W.alpha_composite(img(face(n).a,5),(i*340,650))
    W.save('body.png')
