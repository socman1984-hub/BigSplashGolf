import sys,math
from PIL import Image,ImageDraw
S=sys.argv[1]; src=sys.argv[2]; ang=float(sys.argv[3])
im=Image.open(src).convert('RGB'); m=120/im.size[0]
# building frame: u east-ish along front, v north-ish. origin at map centre O
ox,oz=-33.0,-16.0; a=math.radians(ang)      # front faces 180-ang
W,H=60,56; k=20; out=(W*k,H*k)
# pixel(out)->u,v->x,z->src px ; v up
c,s=math.cos(a),math.sin(a)
def tosrc(px,py):
    u=px/k-W/2; v=H/2-py/k
    x=ox+u*c-v*s; z=oz+u*s+v*c
    return ((x+94)/m,(42-z)/m)
p0=tosrc(0,0);p1=tosrc(1,0);p2=tosrc(0,1)
o=im.transform(out,Image.AFFINE,(p1[0]-p0[0],p2[0]-p0[0],p0[0],p1[1]-p0[1],p2[1]-p0[1],p0[1]),Image.BICUBIC)
d=ImageDraw.Draw(o)
for u in range(-30,31,5):
    d.line([( (u+W/2)*k,0),((u+W/2)*k,H*k)],fill=(255,255,0) if u%10==0 else (150,150,60)); d.text(((u+W/2)*k+3,3),str(u),fill=(255,255,255))
for v in range(-25,29,5):
    d.line([(0,(H/2-v)*k),(W*k,(H/2-v)*k)],fill=(255,255,0) if v%10==0 else (150,150,60)); d.text((3,(H/2-v)*k+2),str(v),fill=(255,255,255))
o.save(S+'/plan.png')
