"""The wrist and elbow behind a hand: the same sums as UOperatorArmsComponent::SolveArm (hinge elbow, elliptical wrist, forearm roll)."""
import numpy as np, math, grip_sim as G
u=G.unit; B=G.B
def fxy(x,y): return G.make_from_xy(x,y)
class Arm:
    def __init__(s,rig):
        k=rig.s; s.r=rig; s.S=B['upperarm_'+k]; s.E=B['lowerarm_'+k]; s.W=B['hand_'+k]; s.L1=np.linalg.norm(s.E-s.S); s.L2=np.linalg.norm(s.W-s.E); f=u(s.W-s.E); s.tw=f
        kd=u(rig.Mid1-rig.H0); fl=np.cross(kd,rig.palmar); fl=u(fl-f*(fl@f)); dv=u(np.cross(f,fl)); pd=u(rig.head['pinky'][0]-rig.head['index'][0]); dv=-dv if dv@np.cross(kd,pd)<0 else dv; s.fl=fl; s.dv=dv
        U0=u(s.E-s.S); F=np.array([0,1.,0]); fp=u(F-U0*(F@U0)); an=u(np.cross(U0,fp)); b=np.cross(U0,f); sb=np.linalg.norm(b); s.h=b/sb if sb>.14 and b/sb@an>.3 else an; s.R0=fxy(f,s.h).T
    def fore(s,S,W,pole):
        d=W-S; D=np.linalg.norm(d); dr=d/D; D=min(max(D,abs(s.L1-s.L2)+.1),(s.L1+s.L2)*.98); W=S+dr*D; a=(s.L1**2-s.L2**2+D*D)/(2*D); h=math.sqrt(max(s.L1**2-a*a,0)); p=u(pole-dr*(pole@dr)); E=S+dr*a+p*h
        U=u(E-S); F=u(W-E); H=u(np.cross(U,F)+.05*np.cross(U,-p)); return fxy(F,H)@s.R0,E
    def need(s,Q,Qh):
        """flexion, deviation, forearm roll it asks for (deg), and how far past the limits that is"""
        R=Q.T@Qh; w=math.sqrt(max(0,1+np.trace(R)))/2; 
        q=np.array([R[2,1]-R[1,2],R[0,2]-R[2,0],R[1,0]-R[0,1]])/(4*w) if w>1e-4 else np.array([1.,0,0]); t=2*math.atan2(q@s.tw,w); t=(t+math.pi)%(2*math.pi)-math.pi
        Rs=R@G.rot(s.tw,t).T; c=np.clip((np.trace(Rs)-1)/2,-1,1); a=math.acos(c); v=np.array([Rs[2,1]-Rs[1,2],Rs[0,2]-Rs[2,0],Rs[1,0]-Rs[0,1]]); n=np.linalg.norm(v); v=v/n*a if n>1e-9 else v
        f,d=math.degrees(v@s.fl),math.degrees(v@s.dv); t=math.degrees(t); fl=85 if f>=0 else 75; dl=50 if d>=0 else 35; e=math.sqrt((f/fl)**2+(d/dl)**2); over=max(0,(1-1/e))*math.hypot(f,d) if e>1 else 0; return f,d,t,over+max(0,abs(t)-88),e
    def best(s,S,W,Qh,pole,nat=2.0,wr=1.):
        dr=u(W-S); p0=u(pole-dr*(pole@dr)); p1=np.cross(dr,p0); out=None
        for k in range(-16,17):
            a=math.radians(6*k); p=p0*math.cos(a)+p1*math.sin(a); Q,E=s.fore(S,W,p); n=s.need(Q,Qh); up=p[2]
            c=n[3]*wr+.12*max(0,n[4]-.8)*100*.5*wr+(1-math.cos(a))*nat*10+(max(0,up-.2)*60)
            if out is None or c<out[0]: out=(c,a,n,E,Q)
        return out
HELD={'hip':np.array([38.,9,-11]),'aim':np.array([32.,0,-1.54])}; SH={'r':np.array([-7.,18,-21]),'l':np.array([-7.,-18,-21])}; POLE={'hip':(0,.9,-.8),'aim':(-.15,.55,-1.)}
def look(rigs,bones,arms,verbose=False):
    tot={}
    for k in 'rl':
        for w,P in HELD.items():
            _,Qh,W=bones[k][('hand',0)]; p=np.array(POLE[w],float); p=p*[1,-1 if k=='l' else 1,1]; o=arms[k].best(SH[k],W+P,Qh,u(p)); tot[k+w]=o
            if verbose: print(k,w,'flex %.0f dev %.0f roll %.0f over %.1f, elbow turned %.0f'%(*o[2][:4],math.degrees(o[1])))
    return tot
