import json,math,numpy as np
from PIL import Image,ImageDraw,ImageFont
def gaussian_filter(a,s):
    k=np.exp(-.5*(np.arange(-5,6)/s)**2); k/=k.sum()
    for ax in (0,1): a=sum(np.roll(a,i-5,ax)*w for i,w in enumerate(k))
    return a
def map_coordinates(a,yx,order=1):
    y,x=yx; y0=np.floor(y).astype(int); x0=np.floor(x).astype(int); v=y-y0; u=x-x0
    return (a[y0,x0]*(1-u)+a[y0,x0+1]*u)*(1-v)+(a[y0+1,x0]*(1-u)+a[y0+1,x0+1]*u)*v
im=Image.open('photo.png').convert('RGB'); A=np.asarray(im).astype(float)
V=A[...,0]*.5+A[...,1]*.8-A[...,2]*.3; grey=gaussian_filter((A[...,1]-np.maximum(A[...,0],A[...,2])<6).astype(float)*(V>110),1.2); V=gaussian_filter(V,1.5)
FW={'3':[(1000,1590),(1015,1577),(1040,1577),(1080,1590),(1130,1622),(1200,1655),(1270,1690),(1320,1715),(1335,1740),(1325,1765),(1295,1772),(1250,1765),(1180,1735),(1110,1695),(1050,1650),(1005,1620)],
'10':[(1145,2375),(1155,2355),(1180,2348),(1300,2308),(1400,2282),(1500,2235),(1600,2203),(1640,2198),(1665,2195),(1668,2215),(1655,2245),(1620,2255),(1500,2298),(1400,2335),(1300,2370),(1250,2390),(1175,2398),(1150,2390)],
'14':[(1918,2240),(1935,2230),(2000,2228),(2060,2228),(2100,2245),(2125,2290),(2160,2340),(2185,2380),(2190,2405),(2180,2422),(2160,2428),(2140,2415),(2115,2375),(2090,2330),(2065,2290),(2030,2272),(1990,2270),(1930,2270),(1918,2255)],
'1':[(1027,2110),(1040,2080),(1100,2035),(1200,2008),(1350,2000),(1500,2002),(1545,2010),(1550,2025),(1530,2045),(1480,2055),(1300,2060),(1200,2062),(1150,2078),(1090,2108),(1055,2130),(1032,2130)],
'2':[(665,1580),(690,1575),(740,1600),(800,1635),(860,1670),(893,1695),(895,1730),(870,1765),(845,1770),(810,1755),(760,1710),(700,1660),(670,1620)],
'2b':[(970,1790),(980,1772),(1010,1770),(1080,1795),(1180,1835),(1260,1865),(1298,1890),(1300,1920),(1280,1935),(1200,1920),(1120,1895),(1040,1850),(985,1815)],
'9':[(872,2265),(900,2238),(950,2222),(1050,2210),(1150,2190),(1250,2165),(1350,2152),(1410,2148),(1428,2163),(1428,2180),(1400,2195),(1300,2210),(1200,2230),(1100,2255),(1000,2275),(900,2292),(875,2280)],
'11':[(1020,2585),(1030,2570),(1060,2565),(1130,2572),(1200,2570),(1270,2545),(1350,2510),(1430,2475),(1490,2468),(1500,2480),(1495,2500),(1450,2525),(1380,2555),(1300,2590),(1230,2615),(1150,2620),(1060,2610),(1025,2600)],
'12':[(1280,2710),(1285,2690),(1310,2680),(1350,2680),(1450,2695),(1530,2715),(1600,2745),(1620,2765),(1620,2785),(1600,2800),(1560,2798),(1500,2780),(1400,2755),(1310,2738),(1285,2730)],
'8':[(1890,1635),(1905,1612),(1930,1612),(1945,1635),(1940,1680),(1920,1740),(1885,1810),(1840,1880),(1800,1930),(1760,1975),(1730,1995),(1722,1980),(1735,1930),(1770,1870),(1810,1800),(1850,1740),(1870,1690)]}
def even(P,step,n=None):
    P=np.array(P+P[:1],float); s=np.r_[0,np.cumsum(np.hypot(*np.diff(P,axis=0).T))]; n=n or int(s[-1]/step); t=np.arange(n)*s[-1]/n
    return np.c_[np.interp(t,s,P[:,0]),np.interp(t,s,P[:,1])]
def rnd(P,k):  # (corners rounded)
    for _ in range(k): P=(np.roll(P,1,0)+2*P+np.roll(P,-1,0))/4
    return P
def snap(P,R=14):
    Q=rnd(even(P,6),4); cx=0
    for reach in (R,7):
        T=np.roll(Q,-1,0)-np.roll(Q,1,0); T/=np.hypot(*T.T)[:,None]; N=np.c_[T[:,1],-T[:,0]]
        a=np.sum(Q[:,0]*np.roll(Q[:,1],-1)-np.roll(Q[:,0],-1)*Q[:,1]); N*=1 if a>0 else -1   # (outward)
        o=np.arange(-reach,reach+1); smp=lambda d: map_coordinates(V,[(Q[:,1,None]+N[:,1,None]*(o+d)),(Q[:,0,None]+N[:,0,None]*(o+d))],order=1)
        E=sum(smp(-d)-smp(d) for d in (2,4,6))/3; E=sum(np.roll(E,k,0) for k in range(-2,3))/5
        Gy=map_coordinates(grey,[(Q[:,1,None]+N[:,1,None]*(o-1)),(Q[:,0,None]+N[:,0,None]*(o-1))],order=1); C=-np.clip(E,-3,12)+.02*np.abs(o)+40*np.maximum.accumulate(Gy*(o>=-4),axis=1); n,m=C.shape; J=np.abs(o[:,None]-o[None,:]); pen=np.where(J<=2,J*1.2,99)
        best=C[0].copy(); D=np.vstack([C,C]); back=[]; cost=D[0]
        for i in range(1,2*n): q=cost[:,None]+pen; b=q.argmin(0); back.append(b); cost=q.min(0)+D[i]
        k=cost.argmin(); path=[k]
        for b in back[::-1]: k=b[k]; path.append(k)
        path=np.array(path[::-1])[n//2:n//2+n]; off=np.roll(o[path],n//2); Q=rnd(Q+N*off[:,None],1)
    return Q,E
old=json.load(open('traced.json')); w,h=im.size; un=lambda p:(p[0]/.4+w/2,h/2-p[1]/.4); out={}
a=im.copy(); b=im.copy(); da=ImageDraw.Draw(a); db=ImageDraw.Draw(b)
for f in old['features']['fairway']: L=[un(p) for p in f['pts']]; da.line(L+L[:1],fill=(120,255,120),width=3)
for k,P in FW.items():
    Q,_=snap(P); out[k]=Q.round(1).tolist(); L=[tuple(p) for p in Q]; db.line(L+L[:1],fill=(255,60,220),width=3)
json.dump(out,open('fairways.json','w'))
S=[]; f=ImageFont.truetype('arialbd.ttf',30)
for t,(x,y,ww,hh) in (('3',(960,1530,420,280)),('10',(1120,2130,620,310)),('14',(1880,2180,350,290))):
    for i,l in ((a,'before'),(b,'now')):
        c=i.crop((x,y,x+ww,y+hh)).resize((800,int(800*hh/ww)),3); ImageDraw.Draw(c).text((10,8),f'Hole {t}: {l}',fill='white',font=f,stroke_width=3,stroke_fill='black'); S.append(c)
H=[S[i].height for i in (0,2,4)]; o=Image.new('RGB',(1610,sum(H)+20)); y=0
for r in range(3): o.paste(S[2*r],(0,y)); o.paste(S[2*r+1],(810,y)); y+=H[r]+10
o.save('fw.jpg',quality=92); b.crop((600,1500,2250,2850)).save('fw_all.jpg',quality=88)
