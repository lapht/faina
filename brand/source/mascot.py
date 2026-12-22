# SPDX-License-Identifier: GPL-3.0-or-later
from px import *
def mir(p,W=63): return p+[(W-x+.0,y) for x,y in reversed(p)]
def base(dy=0, ears=0):
    g=G(64,64)
    # long tubular neck and shoulders
    body=g.poly(mir([(20,28),(18.5,38),(17,45),(13,52),(10,58),(9,64)]))
    shaded(g,body,'fur0','fur1','fur2',3,0,1,0)
    # padlock bib: raised shackle, right leg out of the body
    sh=(g.ell(31.5,46,9.6,7.6)&(g.yy<=46))|g.rect(22,46,41,52)
    inn=(g.ell(31.5,46.5,5.6,4)&(g.yy<=46))|g.rect(26,46,37,52)
    sh&=~inn; sh&=~g.rect(37,49,43,53)
    lk=g.rect(20,52,43,62)&~g.rect(20,52,20,52)&~g.rect(43,52,43,52)&~g.rect(20,62,20,62)&~g.rect(43,62,43,62)
    g.put(sh&body,'cream1'); g.put((sh&~shift(sh,-1,0)&(g.xx>36))&body,'cream0')
    g.put(lk,'cream1'); g.put(g.rect(43,53,43,61)|g.rect(21,62,42,62),'cream0')
    g.put(g.ell(31.5,55.5,2.6,2.6)|g.rect(31,57,32,60),'out')
    # ears: short, broad, set on the corners of the skull, pale rim
    for s in (0,1):
        f=lambda p:[(63-x if s else x,y+dy+ears) for x,y in p]
        e=g.poly(f([(11,20),(7.5,15),(6.5,10),(8,6),(11,4),(14.5,4.5),(18,7),(21,12),(16,20)]))
        g.put(e,'cream1' if not s else 'cream0')
        g.put(g.poly(f([(12,20),(9.5,15),(8.5,10.5),(10,7.5),(12,6.5),(14.5,7),(17.5,9.5),(20,14),(16,20)])),'fur1')
        g.put(g.poly(f([(13,20),(11.5,15),(11,11.5),(12.5,9.5),(14.5,10.5),(17,14),(16,20)])),'fur0')
    # head: broad flat skull, cheek tufts, long tapering snout
    prof=[(25,7.5),(19,8.5),(14,12),(11.5,17),(11,22),(9.5,26),(13,28.5),(14.5,31),(18.5,32.5),(21.5,36),(24.5,39.5),(28,42)]
    hd=g.poly(mir([(x,y+dy) for x,y in prof]))
    g.put(shift(hd,0,1)&body,'fur0'); shaded(g,hd,'fur0','fur1','fur2',2,2,1,1)
    # paler snout running up between the eyes
    br=g.poly(mir([(29.5,14+dy),(28.5,22+dy),(26,28+dy),(23,33+dy),(24.5,38+dy),(28,41+dy)])); g.put(br&hd,'fur2')
    mz=g.poly(mir([(27,31+dy),(23.5,34+dy),(24.5,38.5+dy),(28,41.5+dy)])); g.put(mz&hd,'cream1')
    g.put(mz&hd&~shift(mz&hd,0,-1),'cream0')
    g.art(28,29+dy,['.nnnnnn.','nhhnnnnd','nnnnnnnd','.nnnndd.','..dddd..'],{'n':'nose1','h':'white','d':'nose0'})
    return g
E_={'a':'amber1','b':'amber0','o':'out','w':'white','f':'fur1','s':'fur0','c':'cream1','h':'fur2'}
# eye art 10 wide x 9 high, for the left eye; right eye mirrored (glint is re-placed)
EYES={
 'half':   ['..........','..........','oooooooooo','ssssssssss','oooooooooo','oaaaoooaao','.oabooobo.','..oooooo..'],
 'open':   ['..........','..oooooo..','.oaaaaaao.','oaaaoooaao','oaaaoooaao','oaaaoooaao','.oabooobo.','..oooooo..'],
 'wide':   ['..oooooo..','.occccccco','occcccccco','occccoocco','occccoocco','occcccccco','.occcccco.','..oooooo..'],
 'happy':  ['..........','..........','...oooo...','..oooooo..','.ooo..ooo.','ooo....ooo','oo......oo','..........'],
 'closed': ['..........','..........','..........','..........','oo......oo','ooo....ooo','.oooooooo.','...oooo...'],
 'side':   ['..........','..oooooo..','ossssssso.','oooooooooo','oaaaaaoooo','oaaaaaoooo','.oabbbooo.','..oooooo..'],
 'angry':  ['oo........','ooooo.....','osssoooo..','oaassssooo','oaaaoosssо'.replace('о','o'),'oaaaoooaao','.oabooobo.','..oooooo..'],
 'sad':    ['.......ooo','....ooooo.','..oosssso.','oosssaaaao','oaaaoooaao','oaaaoooaao','.oabooobo.','..oooooo..'],
 'dizzy':  ['..........','.oo....oo.','..oo..oo..','...oooo...','....oo....','...oooo...','..oo..oo..','.oo....oo.'],
}
def eyes(g,l,r,dy=0,gl=True):
    for side,n in ((0,l),(1,r)):
        rows=EYES[n]
        if side and n!='side': rows=[q[::-1] for q in rows]
        x=16 if not side else 38
        g.art(x,18+dy,rows,E_)
        if gl and n in('half','open','angry','sad'):
            px=x+(4 if not side else 3); g.a[(23 if n in('half',) else 21 if n=='open' else 23)+dy,px]=IDX['white']
M_={'o':'out','c':'cream1','w':'white','n':'nose1','d':'nose0','s':'cream0'}
MOUTH={  # drawn from x=24,y=32 (16 wide)
 'flat':  ['.......oo.......','.......oo.......','....oooooooo....'],
 'smile': ['.......oo.......','...o...oo...o...','....ooo..ooo....'],
 'smirk': ['.......oo....o..','.......oo...oo..','....oooooooow...','...........ww...'],
 'open':  ['.......oo.......','.....oooooo.....','.....odddoo.....'.replace('oo.','do.'),'.....onnndo.....','......oooo......'],
 'teeth': ['.......oo.......','...oooooooooo...','...owowowowoo...'.replace('oo.','wo.'),'...oooooooooo...'],
 'sad':   ['.......oo.......','.....oooooo.....','....oo....oo....'],
 'wavy':  ['.......oo.......','.......oo.......','....oo..oo..o...','......oo..oo....'],
 'small': ['.......oo.......','.......oo.......','......oooo......'],
}
def brow(g,kind,dy=0):
    if kind=='raise': g.art(37,13+dy,['...ooooo..','.ooo...ooo'],E_)
def face(name,blink=False,look=None):
    S=dict( # eyes L/R, mouth, extras
     idle=('half','half','flat'), smirk=('half','open','smirk'), happy=('happy','happy','smile'),
     scan=('side','side','small'), alert=('wide','wide','open'), critical=('angry','angry','teeth'),
     study=('open','open','smile'), sleep=('closed','closed','small'), lost=('sad','sad','sad'), error=('dizzy','dizzy','wavy'))
    l,r,m=S[name]; ears={'alert':-1,'lost':2,'sleep':1,'critical':1}.get(name,0)
    g=base(0,ears)
    if blink: l=r='closed'
    eyes(g,l,r)
    g.art(24,34,MOUTH[m],M_)
    if name=='smirk': brow(g,'raise')
    if name=='study': # round reading glasses
        for cx in (20.5,42.5):
            ring=g.ell(cx,22.3,8.2,7.4)&~g.ell(cx,22.3,6.9,6.1); g.put(ring,'amber1')
        g.put(g.rect(29,20,34,20),'amber1'); 
    outline(g)
    for x,y in ((21,36),(20,36),(19,35),(18,35),(17,34),(20,38),(19,38),(18,38),(17,39),(16,39)): g.a[y,x]=g.a[y,63-x]=IDX['cream0']
    if name=='sleep': g.art(50,0,['cccccc','....c.','...c..','..c...','.c....','cccccc'],{'c':'violet2'}); g.art(58,8,['cccc','..c.','.c..','cccc'],{'c':'violet2'})
    return g
ORDER=['idle','smirk','happy','scan','alert','critical','study','sleep','lost','error']
if __name__=='__main__':
    W=Image.new('RGBA',(5*340,2*340),'#2A2540')
    for i,n in enumerate(ORDER): W.alpha_composite(img(face(n).a,5),((i%5)*340+10,(i//5)*340+10))
    W.save('faces.png')
