import json,math,numpy as np,sys
J=json.load(open('cams1.json')); wh={1:(750,500),2:(675,351),3:(546,366)}
def ray(k,x,y):
    p=np.array(J['cams'][str(k)]); pp=J['pp'][str(k)]
    yy,t,r=p[3:6]; f=math.exp(p[6])
    F=np.array([math.sin(yy)*math.cos(t),math.cos(yy)*math.cos(t),math.sin(t)]); R=np.array([math.cos(yy),-math.sin(yy),0]); U=np.cross(R,F)
    c,s=math.cos(r),math.sin(r); R2=c*R+s*U; U2=-s*R+c*U
    return p[:3],F+R2*(x-wh[k][0]/2-pp[0])/f-U2*(y-wh[k][1]/2-pp[1])/f
def at(k,x,y,u=None,v=None,h=None):
    o,d=ray(k,x,y); i,c=(0,u) if u is not None else (1,v) if v is not None else (2,h)
    return (o+d*(c-o[i])/d[i]).round(2)
def cone(k,x,y,R,c=(-11.2,1.6)):
    o,d=ray(k,x,y); a=d[0]**2+d[1]**2; b=(o[0]-c[0])*d[0]+(o[1]-c[1])*d[1]; q=(o[0]-c[0])**2+(o[1]-c[1])**2-R*R
    D=b*b-a*q; return None if D<0 else (o+d*(-b-math.sqrt(D))/a).round(2)
