import sys; sys.argv=sys.argv[:1]
import numpy as np, math, json
import grip_sim as G, grip3
from grip3 import *
unit=G.unit
class Skin:
    """fast skinning + which verts are which"""
    def __init__(s,rig):
        s.r=rig; s.P=V_=G.V[rig.sel]; keys=sorted({k for v in rig.vbones for k in v},key=str); s.keys=keys; ix={k:i for i,k in enumerate(keys)}
        s.b=np.array([[ix[a],ix[b]] for a,b in rig.vbones]); s.w=rig.vw; t=rig.tris; n=np.zeros_like(V_); f=np.cross(V_[t[:,1]]-V_[t[:,0]],V_[t[:,2]]-V_[t[:,0]])
        for k in range(3): np.add.at(n,t[:,k],f)
        s.n=n/np.maximum(np.linalg.norm(n,axis=1),1e-9)[:,None]; c=V_.mean(0)
        if ((V_-c)*s.n).sum()<0: s.n=-s.n
        s.main=[keys[i] for i in s.b[:,0]]; s.dom=np.where(s.w[:,0]>=.5,s.b[:,0],s.b[:,1])
        s.pads={}
        for d in G.DIG:
            for j in (0,1,2):
                i=ix[(d,j)]; pal=rig.palmar if d!='thumb' else unit(np.cross(rig.axis['thumb'],unit(rig.head['thumb'][2]-rig.head['thumb'][1])))
                m=(s.dom==i)&(s.n@pal>.55); s.pads[(d,j)]=np.nonzero(m)[0]
        s.palm=np.nonzero((s.dom==ix[('hand',0)])&(s.n@rig.palmar>.6))[0]
    def pose(s,bones):
        R=np.stack([bones[k][1] for k in s.keys]); rp=np.stack([bones[k][0] for k in s.keys]); pp=np.stack([bones[k][2] for k in s.keys]); out=0
        for q in (0,1): i=s.b[:,q]; out=out+s.w[:,q:q+1]*(pp[i]+np.einsum('nij,nj->ni',R[i],s.P-rp[i]))
        return out
class Sec:
    """distance to the grip itself, as a prism of its section"""
    def __init__(s,fr,hull,lo=-6.0,hi=2.2): s.fr=fr; s.h=hull; s.lo=lo; s.hi=hi
    def sd(s,p):
        d=p-s.fr.c; q=np.stack([d@s.fr.ex,d@s.fr.ey],1); h=d@s.fr.a; return np.max(q@s.h.n.T-np.sum(s.h.n*s.h.p,1),axis=1),h
SK={}
def skins(S):
    if not SK:
        for s in 'rl': SK[s]=Skin(S['rigs'][s])
    return SK
def gaps(S):
    K=skins(S); sec=Sec(S['fr'],S['hf']); P={s:K[s].pose(S['bones'][s]) for s in 'rl'}; out={}
    for d in ('middle','ring','pinky'):
        for j in (0,1,2):
            i=K['r'].pads[(d,j)]; g,h=sec.sd(P['r'][i]); out['r_%s%d'%(d,j)]=(np.sort(g)[:max(4,len(g)//8)].mean(),g.min())
    g,h=sec.sd(P['r'][K['r'].palm]); m=(h>-6)&(h<2.2); out['r_palm']=(np.percentile(g[m],25),g[m].min(),(g[m]<.3).mean())
    # left hand: against the grip and against the right hand's skin
    from scipy.spatial import cKDTree
    t=cKDTree(P['r']); 
    def near(i):
        q=P['l'][i]; g,h=sec.sd(q); g=np.where((h>-6)&(h<2.2),g,9.); e,_=t.query(q); return np.minimum(g,e-.12),g
    for d in ('index','middle','ring','pinky'):
        for j in (0,1,2): a,g=near(K['l'].pads[(d,j)]); out['l_%s%d'%(d,j)]=(np.sort(a)[:max(4,len(a)//8)].mean(),g.min())
    a,g=near(K['l'].palm); out['l_palm']=(np.percentile(a,15),g.min(),(a<.35).mean())
    return out,P
def show(S,tag=None):
    o,P=gaps(S)
    for k,v in o.items(): print('%-10s'%k,' '.join('%6.2f'%x for x in v),end='   ' if not k.endswith('2') and 'palm' not in k else '\n')
    if tag:
        posed={'hand_'+s:(P[s],S['rigs'][s].tris) for s in 'rl'}
        for v in ('eye','left','front','right'): G.render(posed,'./%s_%s.png'%(tag,v),res=(800,560),**CAMS[v])
        from PIL import Image
        I=[Image.open('./%s_%s.png'%(tag,v)).convert('RGB') for v in ('eye','left','front','right')]; M=Image.new('RGB',(1600,1120)); [M.paste(i,(k%2*800,k//2*560)) for k,i in enumerate(I)]; M.save('/tmp/hs_%s.jpg'%tag)
    return o
if __name__=='__main__': show(solve(),'base')
