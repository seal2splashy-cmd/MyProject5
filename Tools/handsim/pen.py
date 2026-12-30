"""Penetration of the posed hands into the real G21 frame + magazine mesh (slice + ray parity test)."""
import os
HERE = os.path.dirname(os.path.abspath(__file__))
import numpy as np, json, math
import grip_sim as G
_cache={}
def _load(fr, step=0.25):
    key=id(fr)
    if key in _cache: return _cache[key]
    V=np.load(HERE + '/frame_v.npy'); F=json.load(open(HERE + '/frame_f.json'))
    D=V-fr.c; X=D@fr.ex; Y=D@fr.ey; H=D@fr.a
    E=set()
    for f in F:
        for i in range(len(f)):
            a,b=f[i],f[(i+1)%len(f)]; E.add((min(a,b),max(a,b)))
    E=np.array(list(E)); hs=np.arange(H.min(),H.max(),step); segs={}
    # each face edge crossing gives a point; per face we get a segment between its 2 crossing points
    for k,h in enumerate(hs):
        S=[]
        for f in F:
            pts=[]
            for i in range(len(f)):
                p,q=f[i],f[(i+1)%len(f)]
                if (H[p]-h)*(H[q]-h)<0:
                    t=(h-H[p])/(H[q]-H[p]); pts.append((X[p]+t*(X[q]-X[p]),Y[p]+t*(Y[q]-Y[p])))
            if len(pts)>=2: S.append((pts[0],pts[1]))
        segs[k]=np.array(S) if S else np.zeros((0,2,2))
    _cache[key]=(hs,segs); return hs,segs
def inside_depth(fr, pts3):
    hs,segs=_load(fr); out=[]
    for p in pts3:
        q,h=fr.to2(p); k=int(round((h-hs[0])/(hs[1]-hs[0])))
        if k<0 or k>=len(hs): out.append(0.0); continue
        S=segs[k]
        if len(S)==0: out.append(0.0); continue
        a=S[:,0]; b=S[:,1]
        cond=((a[:,1]>q[1])!=(b[:,1]>q[1]))
        xi=a[:,0]+(q[1]-a[:,1])*(b[:,0]-a[:,0])/(b[:,1]-a[:,1]+1e-12)
        n=np.sum(cond&(xi>q[0]))
        if n%2==1:
            # distance to nearest segment
            ab=b-a; t=np.clip(np.einsum('ij,ij->i',q-a,ab)/np.maximum(np.einsum('ij,ij->i',ab,ab),1e-12),0,1)
            d=np.min(np.linalg.norm(a+ab*t[:,None]-q,axis=1)); out.append(d)
        else: out.append(0.0)
    return np.array(out)
