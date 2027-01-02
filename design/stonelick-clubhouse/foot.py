import numpy as np,math,json
from pathlib import Path
from PIL import Image; Image.MAX_IMAGE_PIXELS=None
C=(Path.home()/'Documents/OpenTeeGolf/Courses/The_Golf_Club_at_Stonelick_Hills').as_posix()+'/'
H=np.array(Image.open(C+'heightmap.png')).astype(float)/65535*94.05616815692011
def g(x,z):
    X=x+1008;Y=1008-z;i,j=int(Y),int(X);f,q=Y-i,X-j
    return H[i,j]*(1-f)*(1-q)+H[i+1,j]*f*(1-q)+H[i,j+1]*(1-f)*q+H[i+1,j+1]*f*q
W,D,x0,z0,yaw=48.10,44.70,-35.1,-12.5,math.radians(165.5)
Fr=(math.sin(yaw),math.cos(yaw)); Rt=(math.cos(yaw),-math.sin(yaw))   # the game's front and right
# outline just inside the walls, u to the right seen from the lake, v away from it
pod=[(-11.2+11.5*math.cos(math.radians(a)),1.6+11.5*math.sin(math.radians(a))) for a in range(-158,-29,16)]
P=[(-24.1,13.5),(-24.1,2.2),(-22.0,1.8)]+pod+[(1.6,-3.4),(4.9,-3.4),(4.9,-5.3),(20.4,-5.3),(20.4,1.9),(21.8,1.9),(21.8,7.2),(20.4,7.2),(20.4,13.5),(17.0,13.5),(17.0,16.6),(7.8,16.6),(7.8,13.5)]
S=[]; hi=-1e9; lo=1e9; pts=[]
for u,v in P:
    X,Y=u+1.15,v-3.95                       # model: X right, Y back
    # viewed from the front the model's right (+X) is the game's -Right
    e=(-Rt[0]*X-Fr[0]*Y,-Rt[1]*X-Fr[1]*Y); pts.append((x0+e[0],z0+e[1]))
    S.append([round((e[0]*Rt[0]+e[1]*Rt[1])/W,4),round((e[0]*Fr[0]+e[1]*Fr[1])/D,4)])
for a,b in zip(pts,pts[1:]+pts[:1]):
    n=max(1,min(60,math.ceil(math.dist(a,b)/2)))
    for k in range(n):
        q=g(a[0]+(b[0]-a[0])*k/n,a[1]+(b[1]-a[1])*k/n); hi=max(hi,q); lo=min(lo,q)
mid=g(x0,z0)
a=math.radians(14.5); c,s=math.cos(a),math.sin(a)
chk=max(math.dist(p,(-33+u*c-v*s,-16+u*s+v*c)) for p,(u,v) in zip(pts,P))
print('outline vs the plan, worst m',round(chk,2),'Hi',round(hi,2),'Lo',round(lo,2),'mid',round(mid,2),'foundation top above pond',round(max(hi,mid)+.02-80.2,2),'sink',round(max(hi,mid)-79.2,2))
json.dump(S,open(Path(__file__).resolve().parent/'shape.json','w'))
