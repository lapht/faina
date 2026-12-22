# SPDX-License-Identifier: GPL-3.0-or-later
"""Faina pixel art toolkit. Every sprite is a grid of palette indices, so PNG and SVG come from one source."""
import numpy as np, math
from PIL import Image
PAL = {  # single source for sprite colours
 'out':'#12101C','fur0':'#4A3037','fur1':'#7D5346','fur2':'#AE7F5E','cream0':'#D8BFA4','cream1':'#F4E9D8',
 'nose0':'#B65F69','nose1':'#EE9A93','amber0':'#C9781A','amber1':'#FFB020','white':'#FFFDF7',
 'mint':'#3DDC97','coral':'#FF5C5C','violet0':'#2A2540','violet1':'#4B4470','violet2':'#8F86B8'}
K = ['']+list(PAL)
IDX = {k:i for i,k in enumerate(K)}
class G:
    def __init__(s,w,h): s.w,s.h=w,h; s.a=np.zeros((h,w),np.uint8); s.yy,s.xx=np.mgrid[0:h,0:w]
    def m(s): return np.zeros((s.h,s.w),bool)
    def rect(s,x0,y0,x1,y1): return (s.xx>=x0)&(s.xx<=x1)&(s.yy>=y0)&(s.yy<=y1)
    def ell(s,cx,cy,rx,ry): return ((s.xx-cx)/rx)**2+((s.yy-cy)/ry)**2<=1
    def poly(s,pts):
        r=s.m(); n=len(pts); x=s.xx+.001; y=s.yy+.001
        for i in range(n):
            (x0,y0),(x1,y1)=pts[i],pts[(i+1)%n]
            if y0==y1: continue
            r^=((y0>y)!=(y1>y))&(x<(x1-x0)*(y-y0)/(y1-y0)+x0)
        return r
    def chain(s,pts,rad):
        """thick smooth stroke through pts (Catmull-Rom), rad per point"""
        r=s.m(); P=[pts[0]]+list(pts)+[pts[-1]]; R=[rad[0]]+list(rad)+[rad[-1]]
        cr=lambda a,b,c,d,t:.5*(2*b+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3)
        for i in range(len(pts)-1):
            for t in np.linspace(0,1,14):
                x=cr(*[P[i+j][0] for j in range(4)],t); y=cr(*[P[i+j][1] for j in range(4)],t)
                q=R[i+1]*(1-t)+R[i+2]*t
                r|=(s.xx-x)**2+(s.yy-y)**2<=q*q
        return r
    def put(s,mask,c): s.a[mask]=IDX[c] if c else 0
    def art(s,x,y,rows,key):
        for j,r in enumerate(rows):
            for i,ch in enumerate(r):
                if ch in key and 0<=y+j<s.h and 0<=x+i<s.w: s.a[y+j,x+i]=IDX[key[ch]] if key[ch] else 0
def shift(m,dx,dy):
    r=np.zeros_like(m); h,w=m.shape
    r[max(dy,0):h+min(dy,0),max(dx,0):w+min(dx,0)]=m[max(-dy,0):h+min(-dy,0),max(-dx,0):w+min(-dx,0)]; return r
def grow(m): return m|shift(m,1,0)|shift(m,-1,0)|shift(m,0,1)|shift(m,0,-1)
def shaded(g,m,lo,mid,hi,sx=2,sy=2,hx=1,hy=1):
    g.put(m,mid); g.put(m&~shift(m,-sx,-sy),lo); g.put(m&~shift(m,hx,hy),hi)
def outline(g):
    f=g.a>0; g.put(grow(f)&~f,'out')
def img(a,scale=1,bg=None):
    lut=np.zeros((len(K),4),np.uint8)
    for k,v in PAL.items(): lut[IDX[k]]=[int(v[i:i+2],16) for i in (1,3,5)]+[255]
    im=Image.fromarray(lut[a],'RGBA')
    if scale>1: im=im.resize((im.width*scale,im.height*scale),Image.NEAREST)
    if bg: b=Image.new('RGBA',im.size,bg); b.alpha_composite(im); im=b
    return im
def svg(a,title=''):
    """one <path> per colour, horizontal runs merged vertically: small and crisp"""
    h,w=a.shape; out=[]
    for k in PAL:
        m=a==IDX[k]; d=[]; done=np.zeros_like(m)
        for y in range(h):
            x=0
            while x<w:
                if m[y,x] and not done[y,x]:
                    x1=x
                    while x1<w and m[y,x1] and not done[y,x1]: x1+=1
                    y1=y+1
                    while y1<h and m[y1,x:x1].all() and not done[y1,x:x1].any(): y1+=1
                    done[y:y1,x:x1]=True; d.append(f'M{x} {y}h{x1-x}v{y1-y}h-{x1-x}z'); x=x1
                else: x+=1
        if d: out.append(f'<path fill="{PAL[k]}" d="{"".join(d)}"/>')
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" shape-rendering="crispEdges" role="img"><title>{title}</title>{"".join(out)}</svg>'
