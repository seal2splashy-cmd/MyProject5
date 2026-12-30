import sys; sys.argv=['x','none']
from solve2 import *
import wrist, math
A=ARMS['l']; rig=RG['l']; HB=G.make_from_xy
def hand(P,phi,roll,pad,a,b,n,kx,kh,ax=np.array([1.,0,0]),fw=np.array([0,1.,.22])):
    ex=u_(fw-ax*(fw@ax)); ey=u_(np.cross(ax,ex)); p=math.radians(phi); N=np.array([math.cos(p),math.sin(p)]); T=np.array([N[1],-N[0]])*-1; F=ex*T[0]+ey*T[1]
    k=u_(np.cross(F,ax)); F=G.rot(k,math.radians(roll))@F; Q=HB(F,-ax)@rig.basis_rest.T
    t=np.linspace(0,2*np.pi,96,endpoint=False); c,s=np.cos(t),np.sin(t); E=np.stack([np.sign(c)*abs(c)**(2/n)*b,np.sign(s)*abs(s)**(2/n)*a],1); sup=(E@N).max(); L=N*(sup+pad); al=(kx-L[0])/T[0]; q=L+T*al; M=P+ex*q[0]+ey*q[1]+ax*kh; return Q,M-Q@(rig.Mid1-rig.H0)
u_=G.unit; B_=G.B
GUNS=dict(pump=((28.,0,-1.65),(2.24,2.16),(26.,10,-15),(21.,0,-5.35)),sawn=((14.,0,-.3),(2.42,1.75),(33.,9,-14),(30.,0,-3.15)),carbine=((22.,0,1.7),(2.16,2.2),(26.,9.5,-16),(21.,0,-7.05)))
def miss(g,phi,roll,dx=0.):
    S,(w,h),hip,aim=GUNS[g]; o=[]
    for P0,w_ in ((hip,'hip'),(aim,'aim')):
        Q,W=hand(np.array(P0)+np.array(S)+[dx,0,0],phi,roll,1.81,h,w,2.5,.55*w,0.); p=np.array(wrist.POLE[w_],float)*[1,-1,1]; b=A.best(wrist.SH['l'],W,Q,u_(p)); o.append((round(b[2][3],1),round(b[2][4],2),round(math.degrees(b[1])),round(float(np.linalg.norm(W-wrist.SH['l'])/(A.L1+A.L2)),2)))
    return o
for g in GUNS:
    print(g,'now',miss(g,-97,-14)); R=[]
    for phi in range(-150,-60,10):
        for roll in range(-60,41,10):
            o=miss(g,phi,roll); R.append((max(o[0][0],o[1][0])+3*max(0,max(o[0][1],o[1][1])-.8)+.02*abs(phi+110)+.01*abs(roll),phi,roll,o))
    R.sort(key=lambda r:r[0]); [print('  ',r[1:]) for r in R[:4]]
