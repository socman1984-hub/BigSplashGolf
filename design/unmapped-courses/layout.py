import json,math
m=json.load(open('photo.json')); B=m['B']; L=json.load(open('snapped.json')); c=lambda P:(sum(p[0] for p in P)/len(P),sum(p[1] for p in P)/len(P))
ll=lambda p:[round(B['maxLat']-p[1]/m['h']*(B['maxLat']-B['minLat']),7),round(B['minLon']+p[0]/m['w']*(B['maxLon']-B['minLon']),7)]
blue=[367,480,393,307,122,361,205,353,412,427,413,401,166,301,402,382,369,384]; BACK={17:(584,424)}
H=[];S=dict(green=[],fairway=[],tee=[],bunker=[])
for h,b in zip(L,blue):
    n=h['number']; q=[BACK.get(n) or c(h['tee'][0]['pts'])]+h['via']+[c(h['green']['pts'])]
    yd=round(sum(math.dist(q[i],q[i+1]) for i in range(len(q)-1))*.4*1.0936); print(n,b,yd,yd-b)
    H.append(dict(number=n,par=h['par'],index=h['index'],card=b,line=[ll(p) for p in q],**({'doubt':'The back tee on the card cannot be seen in the photo'} if n==16 else {})))
    for k in S:
        for s in ([h[k]] if k=='green' else h[k]): S[k].append(dict(hole=n,sure=s['sure'],pts=[ll(p) for p in s['pts']]))
json.dump(dict(version=1,scorecard='https://www.golfpass.com/travel-advisor/courses/15163-california-golf-course/scorecard-and-layout',holes=H,shapes=S),open('layout.json','w'))
