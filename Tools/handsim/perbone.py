"""grip3 with a thickness per finger bone; the same change goes into the C++."""
import fit, grip3, grip_sim as G, numpy as np, math
from grip3 import *
def march(hull,p0,d0,lens,r,sign,max_bend,compress=.25,lo=-.35):
    r=(r,r,r) if np.isscalar(r) else r
    p=np.array(p0,float); d=unit(np.array(d0,float)); out=[]
    for j,L in enumerate(lens):
        rj=max(min(r[j],hull.sd(p)-.02)-compress,0.) if j==0 else max(min(r[j],hull.sd(p)-.02),0.)
        rj=max(min(r[j]-compress,hull.sd(p)-.02),0.)
        a,b=lo,max_bend[j]
        if seg_clear(hull,p,rot2(d,sign*b),L,rj,8): th=b
        elif not seg_clear(hull,p,rot2(d,sign*a),L,rj,8): th=a
        else:
            for _ in range(12):
                m=.5*(a+b)
                if seg_clear(hull,p,rot2(d,sign*m),L,rj,8): a=m
                else: b=m
            th=a
        d=rot2(d,sign*th); p=p+d*L; out.append(th)
    return out
grip3.march=march
if __name__=='__main__':
    # real thickness of each finger bone on its palm side, measured on the skin
    S=grip3.solve(); K=fit.skins(S)
    for s in 'rl':
        r=S['rigs'][s]
        for d in G.DIG[:4]:
            h=r.head[d]; e=[h[1],h[2],h[2]+.8*(h[2]-h[1])]; o=[]
            for j in range(3):
                i=K[s].pads[(d,j)]; a=h[j]; b=e[j]; ab=b-a; P=G.V[r.sel][i]; t=np.clip(((P-a)@ab)/(ab@ab),0,1); D=np.linalg.norm(P-(a+t[:,None]*ab),axis=1); m=(t>.15)&(t<.95); o.append((round(float(np.median(D[m])),2),round(float(np.percentile(D[m],90)),2)))
            print(s,d,o,[round(x,2) for x in r.len[d]])
