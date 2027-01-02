import math,json,sys
Y=.4*1.0936
G=dict(a=(1822,335),b=(1055,897),c=(1212,1168),d=(337,1195),e=(1860,1242),f=(2022,1317),g=(752,1452),h=(637,1537),i=(1550,1713),j=(1455,1832),k=(893,1920),l=(995,2003),m=(1593,2003),n=(1705,2033),o=(1723,2172),p=(811,2273),q=(733,2373),r=(1865,2258),s=(932,2581),t=(2197,2745),u=(1798,2822))
T=[(560,430),(560,500),(382,1480),(382,1560),(380,1645),(690,1427),(865,1530),(1222,942),(1240,1000),(1265,1060),(1145,1075),(1172,1108),(1323,1112),(1987,820),(1985,880),(1945,1325),(1947,1275),(1848,1530),(1640,1620),(1710,1615),(1690,1655),(1780,1620),(1970,1590),(1905,1945),(1817,2130),(1790,2150),(1650,2115),(1715,2108),(1560,2143),(1505,2165),(1432,1670),(1490,1760),(828,2340),(828,2390),(793,2410),(925,2390),(1045,2410),(1690,2360),(1658,2395),(1588,2430),(1700,2810),(1127,2700),(927,2700),(1840,2730),(1947,2720),(2050,2595),(2085,2535),(2240,2570),(2325,2620),(2355,2680)]
F=[[(480,740),(390,1050)],[(1960,700),(1920,420)],[(1230,1300),(1380,1530)],[(1390,1290),(1490,1560)],[(680,1600),(850,1730)],[(1030,1600),(1300,1750)],[(980,1790),(1280,1910)],[(590,1720),(850,1860)],[(1060,2090),(1200,2035),(1500,2015)],[(1420,2170),(950,2240)],[(1170,2370),(1400,2320),(1640,2215)],[(1050,2580),(1280,2580),(1480,2490)],[(1300,2690),(1590,2755)],[(1930,1640),(1850,1800),(1720,1960)],[(2170,2390),(2080,2270),(1940,2250)],[(2080,1460),(2070,1620),(2030,1770)]]
PAR=[4,5,4,4,3,4,3,4,4,4,4,4,3,4,4,4,4,4]
CARD=[[367,352,340],[480,472,401],[393,368,307],[307,301,245],[122,110,100],[361,347,295],[205,172,140],[353,345,216],[412,407,335],[427,410,315],[413,405,320],[401,396,300],[166,156,113],[301,269,234],[402,390,302],[382,318,268],[369,348,304],[384,304,291]]
H=(700,2240)
D=lambda a,b:math.dist(a,b)*Y
def plen(t,f,g):
    L=D(t,f[0])+sum(D(a,b) for a,b in zip(f,f[1:]))+D(f[-1],g); return L

# chains of fairway: one, or two end to end (a par 5's)
ends=[(f,(k,)) for k,a in enumerate(F) for f in (a,a[::-1])]
CH=ends+[(a+b,ka+kb) for a,ka in ends for b,kb in ends if ka!=kb and D(a[-1],b[0])<110 and math.dist(a[0],b[-1])>math.dist(a[0],a[-1])]
def turn(p):
    m=0
    for a,b,c in zip(p,p[1:],p[2:]):
        t=abs(math.degrees(math.atan2(c[1]-b[1],c[0]-b[0])-math.atan2(b[1]-a[1],b[0]-a[0])))%360; m=max(m,min(t,360-t))
    return m
# the ways into each green: a length from every tee box, straight or along fairway
C=[[] for _ in range(18)]
for gk,g in G.items():
    if gk=='q': continue
    ways=[((),())]+[(c,k) for c,k in CH if D(c[-1],g)<(95)]
    for c,k in ways:
        L={}
        for ti,t in enumerate(T):
            p=[t,*c,g]
            if k and (D(t,c[0])>270 or turn(p)>75): continue
            if D(t,g)<60: continue
            d=D(t,g); l=sum(D(a,b) for a,b in zip(p,p[1:])); L[ti]=(l+2*d)/3 if l<d*1.08 else l
        for i in range(18):
            if PAR[i]==3 and k: continue
            bare=8 if PAR[i]>3 and not k else 0
            if len(k)==2 and PAR[i]!=5: continue
            # the back box within reach of the blue yardage, the rest by the other tees, all in one group
            best={}
            for ti,l in L.items():
                e=abs(l-CARD[i][0]); ew=abs(l-CARD[i][1])
                lead=min(e,ew+6)
                if lead>45: continue
                c0=lead/6
                for v in CARD[i][1:]:
                    c0+=min([abs(L[tj]-v) for tj in L if math.dist(T[tj],T[ti])*Y<(CARD[i][0]-v)*1.5+25]+[24])/12
                C[i].append((c0+bare+(4 if len(k)==1 and PAR[i]==5 else 0),ti,gk,k,l))
print('ways per hole',[len(c) for c in C]); [c.sort() for c in C]; C=[c[:160] for c in C]
beam=[(0,H,frozenset(),frozenset(),())]
for i in range(18):
    nx=[]
    for cost,at,ug,uf,path in beam:
        for c,ti,gk,fi,L in C[i]:
            if gk in ug or uf&set(fi): continue
            w=D(at,T[ti])
            if i==9: w=min(w,D(H,T[ti])+120)
            if w>560: continue
            k=cost+c+min(w/35,(w+300)/110)
            if i==17: k+=D(G[gk],H)/25
            nx.append((k,G[gk],ug|{gk},uf|set(fi),path+((i+1,ti,gk,fi,round(L),round(w)),)))
    nx.sort(key=lambda q:q[0]); seen={}; beam=[]
    for q in nx:
        key=(q[1],q[2],q[3]); 
        if key in seen: continue
        seen[key]=1; beam.append(q)
        if len(beam)>=3000: break
    if not beam: print('stuck at',i+1); sys.exit()
best=beam[0][0]
for q in beam[:1]+(lambda S:[x for x in beam[1:] if not (tuple(p[2] for p in x[4]) in S or S.add(tuple(p[2] for p in x[4])))][:5])({tuple(p[2] for p in beam[0][4])}):
    print('score %.1f'%q[0],' '.join(f'{p[0]}{p[2]}' for p in q[4]))
for p in beam[0][4]: print('hole %2d par %d  tee %-12s green %s (%s)  fairway %s  measured %d yd, card %s, walk %d yd'%(p[0],PAR[p[0]-1],T[p[1]],p[2],G[p[2]],p[3],p[4],CARD[p[0]-1],p[5]))
json.dump([[p[0],T[p[1]],p[2],G[p[2]],[q for k in p[3] for q in F[k]]] for p in beam[0][4]],open('route.json','w'))
