"""docs/mesh-slicing/pieces.png from the solver's own output:
  build/bin/body_pieces_selftest.exe dump pieces.csv
  python tools/pieces_image.py pieces.csv docs/mesh-slicing/pieces.png
One colour a piece, red the cut faces."""
import sys, math
from PIL import Image, ImageDraw, ImageFont
src,out=sys.argv[1],sys.argv[2]
rows={}; order=[]; times={}
for line in open(src):
    f=line.strip().split(';'); name,t,pid,cut,slp=f[0],float(f[1]),int(f[2]),int(f[3]),int(f[4])
    pts=[tuple(map(float,p.split(','))) for p in f[5:]]
    if name not in rows: rows[name]={}; order.append(name)
    rows[name].setdefault(t,[]).append((pid,cut,slp,pts))
S=3; W,H,L=250,165,30
im=Image.new('RGB',((W*8+20)*S//2,((H+L)*len(order)+34)*S//2),(250,249,246)); k=S/2
d=ImageDraw.Draw(im)
font=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',int(15*k)); small=ImageFont.truetype('C:/Windows/Fonts/segoeui.ttf',int(12*k))
pal=[(120,146,178),(196,158,104),(132,168,130),(168,136,176),(186,136,128),(112,164,168),(170,170,120),(150,150,160)]
# seen from the front, a little from the side and above
az,el=math.radians(28),math.radians(12)
def view(p):
    x,y,z=p
    r=(-math.sin(az)*x+math.cos(az)*y); f=(math.cos(az)*x+math.sin(az)*y)   # f toward the eye
    u=z*math.cos(el)-f*math.sin(el); dep=f*math.cos(el)+z*math.sin(el)
    return r,u,dep
for i,name in enumerate(order):
    y0=(i*(H+L)+L)*k
    d.text((10*k,y0-24*k),name,fill=(40,40,40),font=font)
    for j,t in enumerate(sorted(rows[name])):
        x0=(j*W+10)*k; sc=70*k; cx=x0+W*k/2; gy=y0+(H-18)*k
        d.text((x0+4*k,y0+(H-14)*k),'%.2f s'%t if t<1 else '%.1f s'%t,fill=(120,120,120),font=small)
        # ground outline
        g=[view(p) for p in [(-.9,-1.3,0),(.9,-1.3,0),(.9,1.3,0),(-.9,1.3,0)]]
        d.polygon([(cx+p[0]*sc,gy-p[1]*sc) for p in g],fill=(238,236,230))
        faces=[]
        for pid,cut,slp,pts in rows[name][t]:
            v=[view(p) for p in pts]
            a=0
            for n in range(len(v)):
                p,q=v[n],v[(n+1)%len(v)]; a+=p[0]*q[1]-q[0]*p[1]
            if a<=0: continue
            # shade
            ax,ay,az_=[pts[1][c]-pts[0][c] for c in range(3)]; bx,by,bz=[pts[2][c]-pts[0][c] for c in range(3)]
            nn=(ay*bz-az_*by,az_*bx-ax*bz,ax*by-ay*bx); ln=math.sqrt(sum(c*c for c in nn)) or 1
            sh=.62+.38*max(0,(nn[0]*.4+nn[1]*.3+nn[2]*.85)/ln)
            col=(176,38,34) if cut else pal[pid%len(pal)]
            faces.append((sum(p[2] for p in v)/len(v),[(cx+p[0]*sc,gy-p[1]*sc) for p in v],tuple(int(c*sh) for c in col)))
        for _,poly,col in sorted(faces,key=lambda f:f[0]):
            d.polygon(poly,fill=col,outline=tuple(int(c*.72) for c in col))
im.resize((im.width*2//3,im.height*2//3),Image.LANCZOS).save(out,optimize=True); print(im.size)
