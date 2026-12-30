"""which way round the hand goes on a magazine so the wrist can do it: all the way from the grip to the belt and back"""
exec(open('under.py').read().split('GUNS=')[0])
from scipy.spatial.transform import Rotation as RR, Slerp
def rotator(p,y,r):          # Unreal FRotator -> matrix
    p,y,r=map(math.radians,(p,y,r)); sp,cp,sy,cy,sr,cr=math.sin(p),math.cos(p),math.sin(y),math.cos(y),math.sin(r),math.cos(r)
    return np.array([[cp*cy,cp*sy,sp],[sr*sp*cy-cr*sy,sr*sp*sy+cr*cy,-sr*cp],[-(cr*sp*cy+sr*sy),cy*sr-cr*sp*sy,cr*cp]]).T
Rg=rotator(20,-9,32); Pg=np.array([42.,3.5,-10])+np.array([-9.,-6,5]); grip=np.array([-3.,0,-7]); Ax=u_(np.array([.37,0,.929])); Right=np.array([0,1.,0]); Fw=u_(np.cross(Right,Ax)); Belt=np.array([17.,-17,-46]); BT=Rg.T@rotator(-28,38,-24)
sl=Slerp([0,1],RR.from_matrix(np.stack([np.eye(3),BT]))); bt=Rg.T@(Belt-Pg)
def at(Out,Away,hold,psi,phi,roll,tilt=0.):
    T=sl(Away).as_matrix(); on=grip+Ax*(hold-Out); H=on*(1-Away)+bt*Away+(Fw*3-Ax*2.5)*math.sin(math.pi*Away); f=G.rot(Ax,math.radians(psi))@Fw; a=G.rot(u_(np.cross(f,Ax)),math.radians(tilt))@Ax if tilt else Ax
    ax=Rg@T@a; fw=Rg@T@f; Q,W=hand(Pg+Rg@H,phi,roll,1.81,1.15,1.75,4.,-.2,1.2,ax,fw); p=u_(np.array([0,-.9,-.8])); b=A.best(wrist.SH['l'],W,Q,p); return b[2][3],b[2][4],b[2][:3]
S=[(3,0,-2.6),(8,0,-2.6),(11.5,0,-2.6),(11.5,.15,-2.6),(11.5,.35,-2.6),(11.5,.6,-2.6),(11.5,1,-2.6),(2.,0,-5.5),(0.,0,-5.5)]
def show(*a): return [(round(at(*s,*a)[0],1),round(at(*s,*a)[1],2)) for s in S]
print('now',show(10,-97,8))
R=[]
for psi in range(-60,61,15):
    for phi in range(-150,-39,15):
        for roll in range(-45,46,15):
            v=[at(*s,psi,phi,roll) for s in S]; R.append((max(x[0] for x in v)+4*max(x[1] for x in v)+.01*(abs(psi)+abs(phi+97)+abs(roll)),psi,phi,roll))
R.sort()
for r in R[:6]: print(r[1:],show(*r[1:]))
