# SPDX-License-Identifier: GPL-3.0-or-later
"""Geometric logo (true vector), plus the pixel wordmark."""
N,C,A='#12101C','#F4E9D8','#FFB020'
def mark(head=A,snout=C,ink=N):
    return (f'<g stroke-linejoin="round"><path fill="{head}" stroke="{head}" stroke-width="4" d="M10 25 8 12 14 7 23 13H41L50 7 56 12 54 25 55 34 42 47 36 57H28L22 47 9 34Z"/>'
     f'<path fill="{snout}" d="M32 27 39 40 42 47.5 36.6 58.4Q36 59 35 59H29Q28 59 27.4 58.4L22 47.5 25 40Z"/>'
     f'<path fill="{ink}" d="M12.5 27.5 27 30.5Q25.8 37 20.2 36.6 13.4 36 12.5 27.5ZM51.5 27.5 37 30.5Q38.2 37 43.8 36.6 50.6 36 51.5 27.5Z"/>'
     f'<path fill="{ink}" d="M32 39.5a5 5 0 0 1 2.6 9.3L36 55H28L29.4 48.8A5 5 0 0 1 32 39.5Z"/></g>')
GL={'f':['...###','..####','..##..','######','######','..##..','..##..','..##..','..##..','..##..','..##..'],
'a':['','','','','.#####.','.######','.....##','.######','##...##','#######','.###.##'],
'i':['aa','aa','','','##','##','##','##','##','##','##'],
'n':['','','','','##.###.','#######','###..##','##...##','##...##','##...##','##...##']}
def word(ink=C,dot=A,u=1):
    x=0; p={'#':'','a':''}
    for ch in 'faina':
        w=max(map(len,GL[ch]))
        for y,r in enumerate(GL[ch]):
            i=0
            while i<len(r):
                if r[i]!='.':
                    j=i
                    while j<len(r) and r[j]==r[i]: j+=1
                    p[r[i]]+=f'M{(x+i)*u} {y*u}h{(j-i)*u}v{u}h-{(j-i)*u}z'; i=j
                else: i+=1
        x+=w+1
    return f'<g shape-rendering="crispEdges"><path fill="{ink}" d="{p["#"]}"/><path fill="{dot}" d="{p["a"]}"/></g>',(x-1)*u,11*u
def wrap(w,h,body,t='Faina'): return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" role="img"><title>{t}</title>{body}</svg>'
def lockup(**k):
    ink=k.pop('word',C); dot=k.pop('dot',A); g,w,h=word(ink,dot,4)
    return wrap(72+w,64,mark(**k)+f'<g transform="translate(72 11)">{g}</g>')
