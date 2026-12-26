"""Vestment: weld, find the heads (centre, up, face, neck), the feet, the hands' and faces' places. -> v_parts.json"""
import bpy,numpy as np,json; from scipy.sparse import coo_matrix; from scipy.sparse.csgraph import dijkstra,connected_components; from scipy.spatial import cKDTree
import sys; sys.path.insert(0,'/home/claude/choir'); from mathutils import Vector; from mathutils.bvhtree import BVHTree; import math
d=np.load('v_lo.npz'); P=d['P'].astype(float); I=d['I'].astype(int); w,inv=np.unique((P*2e5).round().astype(np.int64),axis=0,return_inverse=True); inv=inv.ravel(); W=np.zeros((len(w),3)); W[inv]=P; T=inv[I]; T=T[(T[:,0]!=T[:,1])&(T[:,1]!=T[:,2])&(T[:,0]!=T[:,2])]
E=np.unique(np.sort(np.concatenate([T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]),1),axis=0); L=np.linalg.norm(W[E[:,0]]-W[E[:,1]],axis=1); G=coo_matrix((np.r_[L,L],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(len(W),)*2).tocsr(); print('welded',len(W),len(T))
B=BVHTree.FromPolygons(W.tolist(),T.tolist())
def pick(az,px,py,s=.95,t=(0,0,2.2),el=.25,n=520):
    a=math.radians(az); d=Vector((math.sin(a),-math.cos(a),el)).normalized(); q=(-d).to_track_quat('-Z','Y') if False else d.to_track_quat('Z','Y'); r=q@Vector((1,0,0)); u=q@Vector((0,1,0)); o=Vector(t)+d*5+r*((px-n/2)*s/n)+u*((n/2-py)*s/n); h=B.ray_cast(o,-d); return np.array(h[0])
crown=dict(A=(-.158,.25),B=(.04,.23),C=(.33,.23),D=(-.24,.04),E=(.02,-.077),F=(.144,-.24)); mouth=dict(A=(180,375,315),B=(0,277,155),C=(0,398,198),D=(0,82,262),E=(0,257,230),F=(0,313,303)); H={}
seed=[]
for k,(x,y) in crown.items(): h=B.ray_cast(Vector((x,y,4)),Vector((0,0,-1))); seed.append(h[0]); 
kd=cKDTree(W); sv=[kd.query(np.array(s))[1] for s in seed]; D=dijkstra(G,indices=sv,limit=.75)
for i,k in enumerate(crown):
    c=[]
    for g in np.arange(.06,.52,.03): m=(D[i]>g-.012)&(D[i]<g+.012)&(D[i]<=D.min(0)+1e-9); c.append(W[m].mean(0) if m.sum()>20 else np.full(3,np.nan))
    c=np.array(c); near=W[(D[i]<.13)&(D[i]<=D.min(0)+1e-9)]; A=np.c_[2*near,np.ones(len(near))]; s=np.linalg.lstsq(A,(near**2).sum(1),rcond=None)[0]; r=math.sqrt(s[3]+s[:3]@s[:3]); m=pick(*mouth[k]); H[k]=dict(c=s[:3].tolist(),r=r,mouth=m.tolist(),axis=c.tolist()); print(k,'centre',s[:3].round(3),'r %.3f'%r,'mouth',m.round(3),'axis',[tuple(q.round(2)) for q in c[[4,8,10,12,14]]])
print('pitA',pick(0,180,195).round(3),'pitE',pick(135,237,202).round(3))
# feet: what stands on the floor
low=np.where(W[:,2]<.085)[0]; ix=-np.ones(len(W),int); ix[low]=np.arange(len(low)); e=E[(ix[E]>=0).all(1)]; n,l=connected_components(coo_matrix((np.ones(len(e)),(ix[e[:,0]],ix[e[:,1]])),shape=(len(low),)*2),directed=False)
F=[]
for k in range(n):
    q=W[low[l==k]]
    if len(q)>60 and q[:,2].min()<.03: F.append(dict(c=q.mean(0).tolist(),lo=q.min(0).tolist(),hi=q.max(0).tolist(),n=len(q))); print('foot',len(q),q.mean(0).round(2),np.ptp(q,0).round(2))
json.dump(dict(H=H,F=F),open('v_parts.json','w')); np.savez('v_weld.npz',W=W,T=T,inv=inv)
