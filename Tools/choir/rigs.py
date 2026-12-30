"""bones and weights for the Bellows (b) and the Listeners (l)"""
import bpy,sys,numpy as np,json,math; from mathutils import Vector; from mathutils.bvhtree import BVHTree
from scipy.sparse import coo_matrix,diags; from scipy.sparse.csgraph import dijkstra,connected_components; from scipy.spatial import cKDTree; from scipy.ndimage import grey_dilation,gaussian_filter
N=sys.argv[1]; d=np.load(N+'_lo.npz'); P=d['P'].astype(float); I=d['I'].astype(int); w,inv=np.unique((P*2e5).round().astype(np.int64),axis=0,return_inverse=True); inv=inv.ravel(); W=np.zeros((len(w),3)); W[inv]=P; T=inv[I]; T=T[(T[:,0]!=T[:,1])&(T[:,1]!=T[:,2])&(T[:,0]!=T[:,2])]; np.savez(N+'_weld.npz',W=W,T=T,inv=inv); n=len(W)
VZ,VS=(1.3,2.7) if N=='b' else (.74,2.65); B=BVHTree.FromPolygons(W.tolist(),T.tolist()); kd=cKDTree(W); ss=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
def ray(az,px,py):
    a=math.radians(az); q=Vector((math.sin(a),-math.cos(a),0)); r=Vector((math.cos(a),math.sin(a),0)); o=Vector((0,0,VZ))+q*5+r*((px-500)*VS/1000)+Vector((0,0,1))*((500-py)*VS/1000); h=B.ray_cast(o,-q); assert h[0],(az,px,py); return np.array(h[0])
E=np.unique(np.sort(np.concatenate([T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]),1),axis=0); Ln=np.linalg.norm(W[E[:,0]]-W[E[:,1]],axis=1); G=coo_matrix((np.r_[Ln,Ln],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); A1=coo_matrix((np.ones(2*len(E)),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); Av=diags(1/np.asarray(A1.sum(1)).ravel())@A1
bones={'root':np.zeros(3)}; par={'root':None}; face={}; names=[]; cols=[]
def bone(k,p,q): bones[k]=np.array(p,float); par[k]=q
def add(k,w): names.append(k); cols.append(w)
def along(P0,x):
    """how far along a line of points each x is (in points), and how far off it"""
    P0=np.array(P0); best=np.full(len(x),1e9); t=np.zeros(len(x))
    for i in range(len(P0)-1): v=P0[i+1]-P0[i]; L=v@v; u=(x-P0[i])@v/L; u=np.clip(u,0 if i else -.6,1 if i<len(P0)-2 else 1.6); dd=np.linalg.norm(x-(P0[i]+np.outer(u,v)),axis=1); m=dd<best; best[m]=dd[m]; t[m]=i+u[m]
    return t,best
# ---- what stands on the floor
cut=.10 if N=='b' else .045; low=np.where(W[:,2]<cut)[0]; ix=-np.ones(n,int); ix[low]=np.arange(len(low)); e=E[(ix[E]>=0).all(1)]; k,l=connected_components(coo_matrix((np.ones(len(e)),(ix[e[:,0]],ix[e[:,1]])),shape=(len(low),)*2),directed=False); cs=[low[l==i] for i in range(k)]; cs=[c for c in cs if len(c)>250]; cs.sort(key=lambda c:math.atan2(W[c][:,1].mean(),W[c][:,0].mean())); print('standing on',len(cs),[len(c) for c in cs])
top=.80 if N=='b' else .88; FD=np.stack([dijkstra(G,indices=c[::5],min_only=True,limit=1.7) for c in cs]); fl,fm=FD.argmin(0),FD.min(0); legs=[]
for i,c in enumerate(cs):
    m=(fl==i)&np.isfinite(fm); L=[]
    for g in np.arange(.0,1.5,.035):
        q=W[m&(np.abs(fm-g)<.02)]
        if len(q)<8: continue
        s=np.linalg.norm(q-q.mean(0),axis=1); 
        if g>.25 and (np.percentile(s,80)>.105 or q[:,2].mean()>(.83 if N=='b' else 1.02)): break
        L.append(np.r_[q.mean(0),g])
    L=np.array(L); hip,ank=L[-1,:3],L[1 if N=='l' else 1,:3]; ln=(hip-ank)/np.linalg.norm(hip-ank); off=np.linalg.norm((L[:,:3]-ank)-np.outer((L[:,:3]-ank)@ln,ln),axis=1); j=off.argmax() if off.max()>.03 else len(L)//2; 
    if N=='b': j=np.abs(L[:,2]-.46).argmin()
    legs.append((hip,L[j,:3],ank)); print('leg %2d'%i,'hip',hip.round(2),'knee',L[j,:3].round(2),'ankle',ank.round(2),'bend %.2f'%off.max())
# ---- heads on necks
if N=='b': HP=[('A',(0,271,176),(0,287,196)),('B',(0,389,110),(0,397,124)),('C',(0,500,40),(0,500,66)),('D',(0,608,110),(0,608,131)),('E',(0,714,183),(0,698,207))]; seg=4; HR=.115
else: HP=[('A',(0,389,475),(0,390,532)),('B',(0,406,566),(0,411,592)),('C',(0,461,458),(0,462,507)),('D',(0,504,520),(0,507,583)),('E',(0,587,410),(0,586,468)),('F',None,(0,606,517)),('G',(0,619,540),(0,616,593))]; seg=3; HR=.125
sv=[]; mo=[]
for q,c,m in HP: p=ray(*m); mo.append(p); s=ray(*c) if c else p+np.array([0,.02,.09]); sv.append(kd.query(s)[1])
HD=dijkstra(G,indices=sv,limit=1.35); hl,hm=HD.argmin(0),HD.min(0); hd=[]
for i,(q,_,_) in enumerate(HP):
    m=(hl==i)&np.isfinite(hm); L=[]
    for g in np.arange(.03,1.3,.03):
        p=W[m&(np.abs(hm-g)<.017)]
        if len(p)<8: break
        sp=np.percentile(np.linalg.norm(p-np.median(p,0),axis=1),75)
        if g>.40 and sp>(.125 if N=='b' else .10): break
        L.append(np.r_[p.mean(0),g,sp])
    L=np.array(L); hd.append(L); print('head',q,'line',len(L),'from',L[0,:3].round(2),'to',L[-1,:3].round(2),'%.2f'%L[-1,3])
np.savez(N+'_lines.npz',**{HP[i][0]:hd[i] for i in range(len(HP))}); json.dump(dict(legs=[[q.tolist() for q in g] for g in legs],mouth=[m.tolist() for m in mo]),open(N+'_legs.json','w'))
