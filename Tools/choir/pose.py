import json,numpy as np,math
def rot(ax,deg): a=np.array(ax,float); a/=np.linalg.norm(a); t=math.radians(deg); K=np.array([[0,-a[2],a[1]],[a[2],0,-a[0]],[-a[1],a[0],0]]); return np.eye(3)+math.sin(t)*K+(1-math.cos(t))*K@K
def between(a,b): a=np.array(a,float)/np.linalg.norm(a); b=np.array(b,float)/np.linalg.norm(b); c=np.cross(a,b); s=np.linalg.norm(c); return np.eye(3) if s<1e-8 else rot(c,math.degrees(math.atan2(s,a@b)))
class Rig:
    def __init__(s,n): s.J=json.load(open(n+'_bones.json')); r=np.load(n+'_rig.npz'); s.ix,s.w=r['ix'],r['w']; z=np.load(n+'_weld.npz'); s.W,s.T,s.inv=z['W'],z['T'],z['inv']; s.B={k:np.array(v) for k,v in s.J['bones'].items()}; s.par=s.J['par']; s.names=s.J['names']
    def pose(s,R={},D={},S={}):
        """R: extra turn (in the space of the whole), D: extra shift, S: size, all per bone; children follow"""
        M={}
        def get(b):
            if b in M: return M[b]
            p=s.par[b]; Rp,tp=get(p) if p else (np.eye(3),np.zeros(3)); Rb=R.get(b,np.eye(3))@Rp if b in R else Rp; pos=Rp@s.B[b]+tp+D.get(b,0); L=Rb*S.get(b,1.); M[b]=(L,pos-L@s.B[b]); return M[b]
        A=np.stack([np.c_[get(b)[0],get(b)[1]] for b in s.names]); X=np.einsum('nk,nkij->nij',s.w,A[s.ix]); return np.einsum('nij,nj->ni',X[:,:,:3],s.W)+X[:,:,3]
def normals(V,T): N=np.zeros_like(V); f=np.cross(V[T[:,1]]-V[T[:,0]],V[T[:,2]]-V[T[:,0]]); [np.add.at(N,T[:,i],f) for i in range(3)]; return N/np.maximum(np.linalg.norm(N,axis=1),1e-12)[:,None]
