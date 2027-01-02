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
# each (tee, green) pair's best ways: (length, fairway or -1, straying)
W={}
for ti,t in enumerate(T):
    for gk,g in G.items():
        d=D(t,g); o=[(d,-1,0)] if d<245 else [(d,-1,7)]
        for fi,f in enumerate(F):
            for ff in (f,f[::-1]):
                L=plen(t,ff,g)
                if L<d*1.22 and D(ff[-1],g)<130 and D(t,ff[0])<270: o.append(((L+d)/2 if L<d*1.05 else L,fi,(L/d-1)*6))
        W[ti,gk]=o
def fit(i,L):
    b,w,r=CARD[i]; 
    best=min((abs(L-b)/12,0),(abs(L-w)/12,.3),(abs(L-r)/12,1.2),key=lambda q:q[0]+q[1]); return best[0]+best[1]
C=[[] for _ in range(18)]
for i in range(18):
    for (ti,gk),o in W.items():
        if gk=='q': continue
        best={}
        for L,fi,s in o:
            if PAR[i]==3 and fi>=0: continue
            c=fit(i,L)+s
            if c<9 and c<best.get(fi,(99,))[0]: best[fi]=(c,L)
        for fi,(c,L) in best.items(): C[i].append((c,ti,gk,fi,L))
def near(ti,tj): return D(T[ti],T[tj])<45
beam=[(0,H,frozenset(),frozenset(),())]
for i in range(18):
    nx=[]
    for cost,at,ug,uf,path in beam:
        for c,ti,gk,fi,L in C[i]:
            if gk in ug or (fi>=0 and fi in uf): continue
            w=D(at,T[ti])
            if i==9: w=min(w,D(H,T[ti])+15)
            if w>260: continue
            k=cost+c+(w/35)**1.2
            if i==17: k+=D(G[gk],H)/25
            nx.append((k,G[gk],ug|{gk},uf|({fi} if fi>=0 else set()),path+((i+1,ti,gk,fi,round(L),round(w)),)))
    nx.sort(key=lambda q:q[0]); seen={}; beam=[]
    for q in nx:
        key=(q[1],q[2],q[3]); 
        if key in seen: continue
        seen[key]=1; beam.append(q)
        if len(beam)>=6000: break
    if not beam: print('stuck at',i+1); sys.exit()
best=beam[0][0]
for q in beam[:1]+[x for x in beam[1:] if [p[2] for p in x[4]]!=[p[2] for p in beam[0][4]]][:2]:
    print('score %.1f'%q[0],' '.join(f'{p[0]}{p[2]}' for p in q[4]))
for p in beam[0][4]: print('hole %2d par %d  tee %-12s green %s (%s)  fairway %-3s  measured %d yd, card %s, walk %d yd'%(p[0],PAR[p[0]-1],T[p[1]],p[2],G[p[2]],p[3],p[4],CARD[p[0]-1],p[5]))
json.dump([[p[0],T[p[1]],p[2],G[p[2]],F[p[3]] if p[3]>=0 else None] for p in beam[0][4]],open('route.json','w'))
