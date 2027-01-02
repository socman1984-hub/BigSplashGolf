import numpy as np,math,json,sys
S=sys.argv[1]
# frame: u right, v away from the lake, h above the pond
hn=['E','R','A','TE','TA','CH','PW']      # eave, ridge, cone tip, tower eave, tower tip, chimney top, terrace wall top
h0=[6.5,11.5,12.5,12.5,15,12.2,1.3]
def H(k,p):
    if isinstance(k,(int,float)): return k
    d=dict(zip(hn,p)); s=(d['R']-d['E'])/10.55
    if k=='UE': return d['E']+3.7*s
    if k=='PJ': return d['E']+3.9*s
    return d[k]
obs={
2:[((21.5,-6.4),'E',470,141),((11,4.15),'R',430.5,73.5),((17.7,4.5),'PJ',508,114),((19,4.5),'PJ',520,114),((22.9,.6),'E',541,139),((21.5,.6),'E',526,139),
   ((4.7,-2.7),'UE',315,117.5),((4.7,-6.4),'E',283,142.5),((-11.4,1.35),'A',210,74.5),((2.,4.1),'TA',347.5,38),((-1.1,1.1),'TE',296,58),((21.5,14.7),'E',619,138),((-20.1,-1.3),'CH',118,85),((-19.2,-1.3),'CH',125,84),((-19.2,1.1),'CH',145,85),((-11.5,-14),0,150,223),((-11.5,-14),'PW',150,208)],
3:[((-11.4,1.35),'A',248,77),((4.7,-2.7),'UE',413,121),((4.7,-6.4),'E',438,141.5),((-1.1,7.1),'TE',311,71),((-1.1,1.1),'TE',349,68.5),((5.1,1.1),'TE',399,69.5),((2.,4.1),'TA',354,53.5),
   ((11,4.15),'R',424,88),((-25.2,14.7),'E',51,142.5),((-23.85,1.25),'E',129,141),((-20.1,1.1),'CH',168,80),((-20.1,-1.3),'CH',181,79.5),((-19.2,-1.3),'CH',189,80)],
1:[((21.5,-6.4),'E',360.5,148.8),((-1.1,1.1),'TE',264,118),((5.1,1.1),'TE',284,117.2),((-1.1,7.1),'TE',241.6,116.5),((2.,4.1),'TA',262.6,108.8),((-11.4,1.35),'A',219.5,125.5),((11,4.15),'R',293,124),
   ((4.7,-2.7),'UE',291.5,143),((4.7,-6.4),'E',308,154.8),((-25.2,14.7),'E',136,154),((-23.85,1.25),'E',165,161),((21,-12.3),'PW',383.5,173),((-5.8,-13.4),'PW',293,190.3),((-5.8,-13.7),0,293,194.8),((21,-12.8),0,383.5,179),((-4.6,-18),'PW',312,190.5)]}
wh={1:(750,500),2:(675,351),3:(546,366)}
def cam(p,X):
    # p: pos(3), yaw, pitch, roll, logf
    y,t,r=p[3:6]; f=math.exp(p[6])
    F=np.array([math.sin(y)*math.cos(t),math.cos(y)*math.cos(t),math.sin(t)]); Rr=np.array([math.cos(y),-math.sin(y),0]); U=np.cross(Rr,F)
    c,s=math.cos(r),math.sin(r); R2=c*Rr+s*U; U2=-s*Rr+c*U
    d=X-p[:3]; z=d@F; z=np.where(z>1,z,1)
    return np.stack([f*(d@R2)/z,-f*(d@U2)/z],-1)
nh=len(hn)
def res(p,full=False):
    hp=p[:nh]; lean=p[nh:nh+2]; r=[]; out={}
    for i,k in enumerate((1,2,3)):
        c=p[nh+2+7*i:nh+9+7*i]
        X=np.array([[u-lean[0]*H(a,hp),v-lean[1]*H(a,hp),H(a,hp)] for (u,v),a,_,_ in obs[k]])
        q=cam(c,X)+np.array(wh[k])/2+p[-6+2*i:len(p)-4+2*i]; e=q-np.array([o[2:] for o in obs[k]]); out[k]=e
        if k==2: e=e.copy(); e[-2:,0]*=0
        e=e/(1+(e/float(sys.argv[4]))**2)**.25; r.append(e.ravel())
    r.append(lean*20); r.append(p[-6:]/float(sys.argv[3])); 
    return (out if full else np.concatenate(r))
start=np.array(h0+[0,0]+ [-45,-120,25,.45,-.12,0,math.log(650)] + [75,-65,3,-0.9,0.08,0,math.log(900)] + [-55,-95,3,.5,.08,0,math.log(900)]+[0]*6,float)
best=None; rng=np.random.default_rng(int(sys.argv[2]))
for t in range(7):
    p=start.copy()
    if t: p[nh+2:nh+23]+=np.tile([20,20,4,.12,.04,.01,.25],3)*rng.normal(size=21); 
    lam=1e-1; r=res(p); c=r@r
    for it in range(80):
        J=np.zeros((len(r),len(p)))
        for j in range(len(p)):
            q=p.copy(); e=1e-5*max(1,abs(q[j])); q[j]+=e; J[:,j]=(res(q)-r)/e
        A=J.T@J; g=J.T@r
        st=np.linalg.solve(A+lam*np.diag(np.diag(A)+1e-9),-g); n=p+st; rn=res(n); cn=rn@rn
        if cn<c:
            done=c-cn<1e-7*c; p,r,c=n,rn,cn; lam=max(lam/4,1e-9)
            if done: break
        else:
            lam*=5
            if lam>1e9: break
    if best is None or c<best[0]: best=(c,p); 
c,p=best; print('cost',c); print(dict(zip(hn,p[:nh].round(2))),'lean',p[nh:nh+2].round(3))
for i,k in enumerate((1,2,3)):
    q=p[nh+2+7*i:nh+9+7*i]; print('pp',p[-6+2*i:len(p)-4+2*i].round(0),k,'pos',q[:3].round(1),'deg',np.degrees(q[3:6]).round(1),'f',round(math.exp(q[6])))
for k,e in res(p,True).items():
    for o,x in zip(obs[k],e): print(k,o[0],o[1],x.round(1))
json.dump(dict(h=dict(zip(hn,p[:nh])),pp={k:list(p[-6+2*i:len(p)-4+2*i]) for i,k in enumerate((1,2,3))},lean=list(p[nh:nh+2]),cams={k:list(p[nh+2+7*i:nh+9+7*i]) for i,k in enumerate((1,2,3))}),open(S+'/cams%s.json'%sys.argv[2],'w'))
