"""First-person melee pose/swing prototype: same maths the C++ will use. Camera space, cm (X fwd, Y right, Z up)."""
import math, sys, json
import numpy as np
from PIL import Image, ImageDraw
U=lambda v:(np.asarray(v,float)/max(np.linalg.norm(v),1e-9))
L1,L2=29.6,26.4; PALM=9.6
SH={'r':np.array([-7.,18.,-21.]),'l':np.array([-7.,-18.,-21.])}
def rot(ax,a):
    ax=U(ax);c,s=math.cos(a),math.sin(a);x,y,z=ax
    return np.array([[c+x*x*(1-c),x*y*(1-c)-z*s,x*z*(1-c)+y*s],[y*x*(1-c)+z*s,c+y*y*(1-c),y*z*(1-c)-x*s],[z*x*(1-c)-y*s,z*y*(1-c)+x*s,c+z*z*(1-c)]])
def basis(blade,edge):
    X=U(blade); Z=U(np.asarray(edge)-X*(X@np.asarray(edge))); return np.stack([X,np.cross(Z,X),Z],1)
def rv(R):
    a=math.acos(np.clip((np.trace(R)-1)/2,-1,1))
    if a<1e-6: return np.zeros(3)
    v=np.array([R[2,1]-R[1,2],R[0,2]-R[2,0],R[1,0]-R[0,1]])
    n=np.linalg.norm(v)
    if n<1e-6: w,V=np.linalg.eigh(R); return V[:,-1]*a
    return v/n*a
def slerp(A,B,t):
    w=rv(B@A.T); n=np.linalg.norm(w); return A if n<1e-9 else rot(w,n*t)@A
class Key:
    def __init__(s,h,b,e): s.h=np.array(h,float); s.R=basis(b,e)
TWO=dict(
 rest=Key((43,12,-16.5),(0.36,-0.26,0.90),(1,0,-0.3)),
 sprint=Key((37,11,-24),(0.10,-0.52,0.85),(1,0,0)),
 A=(Key((31,24,-9),(-0.12,0.50,0.86),(0.9,-0.40,0.1)),Key((47,7,-18),(0.88,0.20,0.42),(-0.10,-0.95,-0.30)),Key((42,-14,-26),(0.66,-0.72,-0.20),(-0.70,-0.62,-0.35))),
 B=(Key((33,-9,-11),(-0.02,-0.72,0.69),(0.95,0.30,-0.1)),Key((47,8,-17),(0.88,-0.16,0.44),(0.05,0.97,0.1)),Key((38,25,-17),(0.45,0.86,0.24),(-0.85,0.45,-0.1))),
 C=(Key((22,9,7),(-0.55,0.10,0.83),(0.80,-0.05,0.6)),Key((46,5,-13),(0.90,-0.04,0.42),(0.4,0,-0.9)),Key((42,2,-33),(0.82,-0.10,-0.56),(-0.56,0,-0.83))))
ONE=dict(
 rest=Key((44,15,-16),(0.42,-0.30,0.86),(1,0,-0.4)), sprint=Key((38,17,-25),(0.28,-0.42,0.86),(1,0,0)),
 A=(Key((31,28,-8),(-0.08,0.48,0.87),(0.9,-0.40,0.1)),Key((49,10,-16),(0.90,0.16,0.40),(-0.10,-0.95,-0.30)),Key((43,-8,-26),(0.68,-0.70,-0.22),(-0.68,-0.64,-0.35))),
 B=(Key((36,-4,-10),(0.0,-0.75,0.66),(0.95,0.30,-0.1)),Key((49,13,-15),(0.90,-0.14,0.41),(0.05,0.97,0.1)),Key((40,31,-17),(0.45,0.86,0.24),(-0.85,0.45,-0.1))),
 C=(Key((25,15,6),(-0.55,0.12,0.83),(0.80,-0.05,0.6)),Key((48,10,-12),(0.90,-0.06,0.43),(0.4,0,-0.9)),Key((43,6,-32),(0.82,-0.12,-0.56),(-0.56,0,-0.83))))
W=dict(pipe=dict(set=TWO,main=25,sec=12.5,L=89,r=1.6,m=1.8,wind=.20,strike=.15,rec=.42),crowbar=dict(set=TWO,main=25,sec=12.5,L=70,r=1.3,m=1.5,wind=.17,strike=.135,rec=.36),
 axe=dict(set=TWO,main=33,sec=12,L=85,r=1.8,m=2.8,wind=.27,strike=.18,rec=.52),machete=dict(set=ONE,main=7,sec=None,L=64,r=1.5,m=.9,wind=.13,strike=.115,rec=.28))
ROLL=math.radians(26)
def hand(axis,edge,fore,side,grip,slip):
    ax=U(axis); e=np.asarray(edge)-ax*(ax@edge); f=np.asarray(fore)-ax*(ax@fore)
    e=U(e); f=U(f); 
    if e@f<-0.2: slip=max(slip,.9)
    sec=U(e*(1-slip)+f*slip); 
    roll=math.radians(np.clip(90-math.degrees(math.acos(np.clip(U(fore)@ax,-1,1))),26,42))
    fwd=U(rot(np.cross(sec,ax),roll)@sec)           # fingers lean towards the head
    side_out=np.cross(ax,sec)*(1 if side=='r' else -1)   # palm on the outside
    mcp=grip+side_out*3.4+sec*0.4
    return mcp-fwd*PALM, fwd
def arm(side,grip,axis,edge,slip,lean,fore0=None,pole=None):
    S=SH[side]+lean; fore=fore0 if fore0 is not None else U(grip-S)
    s=1 if side=='r' else -1
    for _ in range(6):
        w,fwd=hand(axis,edge,fore,side,grip,slip)
        d=w-S; D=np.linalg.norm(d); Dc=min(D,(L1+L2)*.98); u=d/D
        al=(L1*L1-L2*L2+Dc*Dc)/(2*Dc); h=math.sqrt(max(L1*L1-al*al,0))
        p=pole if pole is not None else np.array([-.15,.75*s,-.7+.6*np.clip((grip[2]+15)/25,0,1)])
        p=U(p-u*(p@u)); E=S+u*al+p*h; fore=U(S+u*Dc-E)
    bend=math.degrees(math.acos(np.clip(fore@fwd,-1,1)))
    el=math.degrees(math.acos(np.clip(U(E-S)@fore,-1,1)))
    return dict(S=S,E=E,W=S+u*Dc,fwd=fwd,grip=grip,over=D-(L1+L2)*.98,wrist=bend,elbow=el,fore=fore)
def pose(wn,h,R,lean=None,slip=.65):
    w=W[wn]; X,Z=R[:,0],R[:,2]; lean=np.zeros(3) if lean is None else lean
    out={'r':arm('r',h,X,Z,slip,lean)}
    if w['sec'] is not None: out['l']=arm('l',h-X*(w['main']-w['sec']),X,Z,slip,lean)
    return out
def draw(wn,h,R,arms,res=(480,270),fov=100):
    im=Image.new('RGB',res,(74,72,70)); d=ImageDraw.Draw(im); f=res[0]/2/math.tan(math.radians(fov/2)); w=W[wn]
    def pr(p): x=max(p[0],3.); return (res[0]/2+f*p[1]/x,res[1]/2-f*p[2]/x),f/x
    def cap(a,b,ra,rb,c,n=26):
        a,b=np.asarray(a,float),np.asarray(b,float)
        return [((a+(b-a)*t)[0],a+(b-a)*t,ra+(rb-ra)*t,c) for t in np.linspace(0,1,n)]
    P=[]; o=h-R[:,0]*w['main']
    P+=cap(o,o+R[:,0]*w['L'],w['r'],w['r'],(120,118,116),70)
    if wn=='axe': P+=cap(o+R[:,0]*80-R[:,2]*13,o+R[:,0]*80+R[:,2]*16,1.2,3,(170,40,34),30)
    if wn=='crowbar': P+=cap(o+R[:,0]*68,o+R[:,0]*66+R[:,2]*10,1.2,1.2,(90,110,140),20)
    if wn=='pipe': P+=cap(o+R[:,0]*87,o+R[:,0]*87+R[:,2]*6,2,2,(150,90,60),14)
    if wn=='machete': P+=cap(o+R[:,0]*15+R[:,2]*2,o+R[:,0]*60+R[:,2]*2,1.8,1.8,(150,150,155),40)
    for a in arms.values():
        P+=cap(a['S'],a['E'],5.2,4.4,(150,104,80),24)+cap(a['E'],a['W'],5.4,3.1,(170,118,90),30)+cap(a['W'],a['W']+a['fwd']*8.5,3.4,3.8,(196,140,108),16)+cap(a['grip'],a['grip'],3.4,3.4,(206,150,118),1)
    P.sort(key=lambda q:-q[0])
    for x,p,r,c in P:
        if x<4: continue
        (u,v),s=pr(p); k=r*s; sh=1-.25*min(1,x/90)
        d.ellipse([u-k,v-k,u+k,v+k],fill=tuple(int(q*sh) for q in c))
    d.line([res[0]/2-4,res[1]/2,res[0]/2+4,res[1]/2],fill=(255,255,255)); d.line([res[0]/2,res[1]/2-4,res[0]/2,res[1]/2+4],fill=(255,255,255))
    return im
def lean_for(arms):
    o=max(a['over']+3 for a in arms.values()); return np.array([1,0,0])*min(max(o,0),9)
def path(set_,sw,s,start):
    w,c,e=set_[sw]; s=min(max(s,0),1)
    ctl=2*c.h-(w.h+e.h)/2; P=(1-s)**2*w.h+2*s*(1-s)*ctl+s*s*e.h
    q=s**1.18                                            # the head trails the hands, then whips through
    R=slerp(slerp(w.R,c.R,min(q*2,1)),e.R,max(q*2-1,0)) if q>.5 else slerp(w.R,c.R,q*2)
    return P,R
def simulate(wn,seq,dt=1/60,T=None,sub=6):
    w=W[wn]; S=w['set']; H=S['rest'].h.copy(); V=np.zeros(3); R=S['rest'].R.copy(); Om=np.zeros(3); frames=[]; t=0; Pp,Rp=H.copy(),R.copy()
    plan=[]; tt=.15
    for sw,hold in seq: plan.append((tt,sw,hold)); tt+=w['wind']+hold+w['strike']+(w['rec']*.62)
    T=T or tt+w['rec']; tip0=None; peak=0; log=[]
    def target(t):
        cur=None
        for t0,sw,hold in plan:
            if t>=t0: cur=(t0,sw,hold)
        if not cur: return S['rest'].h,S['rest'].R,'rest'
        t0,sw,hold=cur; u=t-t0
        if u<w['wind']+hold: return S[sw][0].h,S[sw][0].R,'wind'
        u-=w['wind']+hold
        if u<w['strike']: x=u/w['strike']; P,Q=path(S,sw,x**1.45 if x<1 else 1,None); return P,Q,'strike'
        u-=w['strike']
        if u<.09: return S[sw][2].h,S[sw][2].R,'end'
        return S['rest'].h,S['rest'].R,'rec'
    h=dt/sub
    while t<T:
        for _ in range(sub):
            P,Q,ph=target(t); m=w['m']
            wp={'rest':19,'wind':24,'strike':58,'end':22,'rec':13}[ph]*(1.8/m)**.25; zp={'strike':.9,'end':1.05,'rec':.85}.get(ph,.8)
            wr={'rest':13,'wind':21,'strike':56,'end':25,'rec':12}[ph]*(1.8/m)**.3; zr={'strike':.9,'end':1.15,'rec':.85}.get(ph,.75)
            Vt=(P-Pp)/h if ph=='strike' else np.zeros(3); Ot=rv(Q@Rp.T)/h if ph=='strike' else np.zeros(3)
            Vt=Vt*min(1,650/max(np.linalg.norm(Vt),1)); Ot=Ot*min(1,21/max(np.linalg.norm(Ot),1e-6)); Pp,Rp=P,Q
            V=V+((P-H)*wp*wp-(V-Vt)*2*zp*wp)*h; H=H+V*h
            Om=Om+(rv(Q@R.T)*wr*wr-(Om-Ot)*2*zr*wr)*h; R=rot(Om,np.linalg.norm(Om)*h)@R if np.linalg.norm(Om)>1e-6 else R
            t+=h; tip=H+R[:,0]*(w['L']-w['main'])
            if tip0 is not None: v=np.linalg.norm(tip-tip0)/h; peak=max(peak,v); log.append((t,v,ph))
            tip0=tip
        a=pose(wn,H,R); a=pose(wn,H,R,lean_for(a)); frames.append((t,ph,H.copy(),R.copy(),a))
    return frames,peak,log
if __name__=='__main__':
    import sys
    wn=sys.argv[1]; 
    fr,peak,log=simulate(wn,[('A',0),('B',0),('C',.25)])
    print(wn,'peak tip %.0f cm/s'%peak,'worst wrist r %.0f l %.0f'%(max(f[4]['r']['wrist'] for f in fr),max([f[4]['l']['wrist'] for f in fr if 'l' in f[4]] or [0])),'worst over %.1f'%max(max(a['over'] for a in f[4].values()) for f in fr))
    ims=[]
    for t,ph,H,R,a in fr[::3 if len(sys.argv)<3 else int(sys.argv[2])]:
        im=draw(wn,H,R,a,(384,216)); ImageDraw.Draw(im).text((5,3),'%.2f %s  r%.0f%s'%(t,ph,a['r']['wrist'],' l%.0f'%a['l']['wrist'] if 'l' in a else ''),fill=(255,230,150)); ims.append(im)
    n=6; Wd=Image.new('RGB',(384*n,216*math.ceil(len(ims)/n)))
    for i,im in enumerate(ims): Wd.paste(im,(384*(i%n),216*(i//n)))
    Wd.save('film_%s.jpg'%wn,quality=85); print(len(ims),Wd.size)
