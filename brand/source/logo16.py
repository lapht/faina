# SPDX-License-Identifier: GPL-3.0-or-later
R=['.aa..........aa.','aaaa........aaaa','aaaaaaaaaaaaaaaa','.aaaaaaaaaaaaaa.','.aaaaaaaaaaaaaa.','.annaaaccaaanna.','.annnnaccannnna.','.aannnaccannnaa.','.aaaaaccccaaaaa.','..aaaaccccaaaa..','...aacnnnncaa...','....acnnnnca....','....accnncca....','.....cnnnnc.....','.....cccccc.....','................']
C={'a':'#FFB020','c':'#F4E9D8','n':'#12101C'}
def svg():
    p=''.join(f'<path fill="{C[k]}" d="'+''.join(f'M{x} {y}h1v1h-1z' for y,r in enumerate(R) for x,ch in enumerate(r) if ch==k)+'"/>' for k in C)
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16" shape-rendering="crispEdges"><title>Faina</title>{p}</svg>'
def im():
    from PIL import Image
    i=Image.new('RGBA',(16,16))
    for y,r in enumerate(R):
        for x,c in enumerate(r):
            if c in C: i.putpixel((x,y),tuple(int(C[c][k:k+2],16) for k in(1,3,5))+(255,))
    return i
