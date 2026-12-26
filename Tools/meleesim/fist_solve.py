import sys; sys.argv=['x','n']
import math, json, numpy as np
import fist_lab as L, grip_sim as G
from grip_sim import rot, unit
from scipy.spatial import cKDTree
from scipy.optimize import differential_evolution, minimize
R=L.R; H=L.H; F=L.F; X,Y,Z=F.T
KEYS=[('hand',0)]+[(d,j) for d in G.DIG for j in range(3)]+[('fore',0)]
IDX=np.array([[KEYS.index(a),KEYS.index(b)] for a,b in R.vbones]); P0=G.V[R.sel]; TR=R.tris; DOM=IDX[:,0]
def skin(QS):
    b=L.bones_from(QS); out=np.zeros_like(P0)
    for s in (0,1):
        for k,key in enumerate(KEYS):
            m=IDX[:,s]==k
            if m.any():
                rp,Q,pp=b[key]; out[m]+=R.vw[m,s][:,None]*(pp+(P0[m]-rp)@Q.T)
    return out
def normals(P):
    n=np.cross(P[TR[:,1]]-P[TR[:,0]],P[TR[:,2]]-P[TR[:,0]]); N=np.zeros_like(P)
    for k in range(3): np.add.at(N,TR[:,k],n)
    N/=np.linalg.norm(N,axis=1,keepdims=True)+1e-9; return N
N0=normals(P0); 
if np.mean(((P0-H)@Z>0)==((N0@Z)>0))<.5: SGN=-1
else: SGN=1
part=lambda *ks: np.isin(DOM,[KEYS.index(k) for k in ks])
def gap(P,N,a,b):
    """signed distance of every vertex in a to the skin of b (negative = inside)"""
    t=cKDTree(P[b]); d,i=t.query(P[a],k=3); q=P[b][i]; n=N[b][i]
    s=((P[a][:,None]-q)*n).sum(2); lat=np.sqrt(np.maximum(d**2-s**2,0))
    v=np.where(s[:,0]<0,s.mean(1),d[:,0]); v[(d[:,0]>1.2)&(v<0)]=d[:,0][(d[:,0]>1.2)&(v<0)]
    return v
FAX={d:unit(np.cross(unit(R.head[d][1]-R.head[d][0]),R.palmar)) for d in G.DIG}
def hinge(d): # real joint axis, flexing
    a=-L.AX[(d,1)][:,2]; return a
def finger(d,m,p,t,ab=0,tw=0):
    a=hinge(d); r=R.rest[d]; c=[math.radians(m)-r[0],math.radians(p)-r[1],math.radians(t)-r[2]]
    base=rot(R.palmar,math.radians(ab)); q0=base@rot(a,c[0]); q1=q0@rot(a,c[1]); q2=q1@rot(a,c[2]); return [q0,q1,q2]
TD=unit(R.head['thumb'][1]-R.head['thumb'][0]); TH=unit(np.cross(TD,Y)) ; TA=R.axis['thumb']
# sign: + flexes across the palm (towards the little finger)
if (rot(TH,.2)@TD-TD)@Y<0: TH=-TH
if (rot(TA,.2)@TD-TD)@Z<0: TA=-TA
def thumb(ab,f0,pr,f1,f2):
    r=np.radians
    q0=rot(TA,r(ab))@rot(TH,r(f0))@rot(TD,r(pr)); q1=q0@rot(TH,r(f1)); q2=q1@rot(TH,r(f2)); return [q0,q1,q2]
