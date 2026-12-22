# SPDX-License-Identifier: GPL-3.0-or-later
"""Night rooftops backdrop, any size."""
from px import *
import random
def scene(w,h,actor=None,ax=0,seed=7,moon=(0.78,0.24),ridge=None):
    r=random.Random(seed); g=G(w,h); g.a[:]=IDX['out']
    # dithered glow towards the horizon
    hz=int(h*.62)
    for y in range(h):
        d=(y-hz*.35)/(hz*.65)
        if d>0:
            m=((g.xx+g.yy)%2==0) if d<.66 else g.m()|True
            if d<.33: m=((g.xx%4==0)&(g.yy%4==0))|((g.xx%4==2)&(g.yy%4==2))
            g.a[y][m[y]]=IDX['violet0']
    for _ in range(w*h//260):
        x,y=r.randrange(w),r.randrange(int(h*.5)); g.a[y,x]=IDX[r.choice(['violet2','violet1','cream0'])]
    mx,my=int(w*moon[0]),int(h*moon[1]); R=max(7,h//11)
    g.put(g.ell(mx,my,R,R),'cream0'); g.put(g.ell(mx-1,my-1,R-1.4,R-1.4),'cream1')
    for dx,dy,q in ((-3,-2,2),(3,3,1.6),(2,-4,1.2)): g.put(g.ell(mx+dx,my+dy,q,q),'cream0')
    # far skyline
    x=-4
    while x<w:
        bw=r.randrange(12,24); top=int(h*.52)+r.randrange(0,int(h*.16)); g.put(g.rect(x,top,x+bw,h),'violet1')
        g.put(g.rect(x+bw,top,x+bw,h),'violet0')
        if r.random()<.5: g.put(g.rect(x+4,top-6,x+4,top),'violet1'); g.put(g.rect(x+2,top-5,x+6,top-5),'violet1')
        for wy in range(top+4,h,6):
            for wx in range(x+3,x+bw-2,5):
                if r.random()<.35: g.put(g.rect(wx,wy,wx+1,wy+2),r.choice(['amber0','violet2','violet0']))
        x+=bw+1
    # near roof: tiled ridge the marten stands on
    ry=ridge or int(h*.8)
    g.put(g.rect(0,ry,w,h),'fur0'); g.put(g.rect(0,ry,w,ry+1),'nose0'); g.put(g.rect(0,ry+2,w,ry+2),'out')
    for j,y in enumerate(range(ry+3,h,5)):
        g.put(g.rect(0,y+4,w,y+4),'out')
        for x in range((j%2)*4,w,8): g.put(g.rect(x,y,x,y+4),'out')
    # chimney and antenna
    cx=int(w*.1); g.put(g.rect(cx,ry-14,cx+9,ry),'fur0'); g.put(g.rect(cx-1,ry-16,cx+10,ry-13),'nose0'); g.put(g.rect(cx+7,ry-12,cx+9,ry-1),'out')
    if actor is not None:
        a=actor.a; ah,aw=a.shape; rows=np.where(a.any(1))[0]; y0=ry-rows[-1]
        for y in range(ah):
            for x in range(aw):
                if a[y,x] and 0<=y+y0<h and 0<=x+ax<w: g.a[y+y0,x+ax]=a[y,x]
    return g
