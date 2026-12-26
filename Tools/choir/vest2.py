"""Vestment: caps for the two holes, bones, weights -> v_rig.npz (weld verts: W, T, UV corner data kept), v_bones.json"""
import bpy,numpy as np,json,math; from mathutils import Vector; from mathutils.bvhtree import BVHTree
from scipy.sparse import coo_matrix,diags; from scipy.sparse.csgraph import dijkstra,connected_components; from scipy.spatial import cKDTree
z=np.load('v_weld.npz'); W,T=z['W'],z['T']; d=np.load('v_lo.npz'); J=json.load(open('v_parts.json')); B=BVHTree.FromPolygons(W.tolist(),T.tolist()); kd=cKDTree(W); V3=lambda p:np.array(p,float)
def ray(az,px,py,s=2.05,t=(0,0,1.0),n=1000):
    a=math.radians(az); q=Vector((math.sin(a),-math.cos(a),0)); r=Vector((math.cos(a),math.sin(a),0)); o=Vector(t)+q*5+r*((px-n/2)*s/n)+Vector((0,0,1))*((n/2-py)*s/n); h=B.ray_cast(o,-q); return (np.array(h[0]) if h[0] else None),np.array(q)
ss=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
E=np.unique(np.sort(np.concatenate([T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]),1),axis=0); Ln=np.linalg.norm(W[E[:,0]]-W[E[:,1]],axis=1); n=len(W); G=coo_matrix((np.r_[Ln,Ln],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); A1=coo_matrix((np.ones(2*len(E)),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); Av=diags(1/np.asarray(A1.sum(1)).ravel())@A1
bones={}; par={}
def bone(k,p,q=None): bones[k]=np.array(p,float); par[k]=q
bone('root',(0,0,0)); [bone('robe_%02d'%(i+1),(0,0.02*i,z_),'root' if i==0 else 'robe_%02d'%i) for i,z_ in enumerate((.35,.90,1.45,1.93))]
Wt={}
# ---- up and down
zs=[.35,.90,1.45,1.93]; b4=np.zeros((n,4)); zz=np.clip(W[:,2],zs[0],zs[-1])
for i in range(3): m=(zz>=zs[i])&(zz<=zs[i+1]); t=(zz[m]-zs[i])/(zs[i+1]-zs[i]); t=t*t*(3-2*t); b4[m,i]=1-t; b4[m,i+1]=t
# ---- the skirt: ten strips, three joints each
NS=10; SK=np.zeros((n,NS*3)); an=np.arctan2(W[:,1],W[:,0]); lv=[1.30,.88,.44]
for s in range(NS):
    a=2*math.pi*s/NS
    for j,zj in enumerate(lv): near=(np.abs(np.angle(np.exp(1j*(an-a))))<.3)&(np.abs(W[:,2]-zj)<.06); r=np.percentile(np.hypot(W[near,0],W[near,1]),70); bone('skirt_%02d_%d'%(s,j+1),(math.cos(a)*r,math.sin(a)*r,zj),'robe_%02d'%(3-min(j,0)) if j==0 else 'skirt_%02d_%d'%(s,j))
u=(an%(2*math.pi))/(2*math.pi)*NS; s0=np.floor(u).astype(int)%NS; f=u-np.floor(u); f=f*f*(3-2*f); hz=W[:,2]; L3=np.stack([ss(.70,1.05,hz)*ss(1.42,1.12,hz),ss(.70,1.05,hz)*0+ss(1.05,.70,hz)*ss(.28,.58,hz),ss(.58,.28,hz)],1); L3[:,0]=ss(1.42,1.05,hz)*(1-ss(1.05,.70,hz)); on=ss(1.45,1.05,hz)
out=ss(.45,.85,np.hypot(W[:,0],W[:,1])/np.maximum(np.interp(hz,[0,2],[.62,.36]),.1)); on=on*out
for j in range(3): SK[np.arange(n),s0*3+j]+=L3[:,j]*(1-f)*on; SK[np.arange(n),((s0+1)%NS)*3+j]+=L3[:,j]*f*on
# ---- feet
fe=[q for q in J['F'] if q['n']>300]; low=np.where(W[:,2]<.085)[0]; ix=-np.ones(n,int); ix[low]=np.arange(len(low)); e=E[(ix[E]>=0).all(1)]; k,l=connected_components(coo_matrix((np.ones(len(e)),(ix[e[:,0]],ix[e[:,1]])),shape=(len(low),)*2),directed=False); cs=[low[l==i] for i in range(k) if (l==i).sum()>300]; print('feet',len(cs))
FD=np.stack([dijkstra(G,indices=c[::6],min_only=True,limit=.45) for c in cs]); FW=np.zeros((n,len(cs))); fl=FD.argmin(0); fm=FD.min(0)
for i,c in enumerate(cs):
    top=W[c][W[c][:,2]>.065]; p=top.mean(0); bone('foot_%02d'%(i+1),(p[0],p[1],.095),'root'); m=(fl==i)&np.isfinite(fm); FW[m,i]=ss(.30,.12,W[m,2]+.25*np.minimum(fm[m],.3))
# ---- heads
base=dict(A=(-.15,.24,2.02),B=(.05,.08,2.05),C=(.25,.14,2.03),D=(-.22,-.01,2.04),E=(.0,-.04,2.08),F=(.09,-.17,2.05)); J['H']['B']['mouth']=[.02,.075,2.41]; J['H']['E']['mouth']=[-.005,-.165,2.27]; hk=list(base); C=np.array([J['H'][q]['c'] for q in hk]); crowns=[kd.query(C[i]+(C[i]-V3(base[q]))/np.linalg.norm(C[i]-V3(base[q]))*J['H'][q]['r']*1.15)[1] for i,q in enumerate(hk)]
HD=dijkstra(G,indices=crowns,limit=.60); hl=HD.argmin(0); hm=HD.min(0); HW=np.zeros((n,18)); face={}
for i,q in enumerate(hk):
    b=V3(base[q]); c=C[i]; ax=c-b; ln=np.linalg.norm(ax); ax/=ln; jw=c-ax*.07; mo=V3(J['H'][q]['mouth']); fw=mo-c; fw-=ax*(fw@ax); fw/=np.linalg.norm(fw); bone('neck_'+q,b,'robe_04'); bone('head_'+q,jw,'neck_'+q); face[q]=dict(fwd=fw.tolist(),up=ax.tolist(),c=c.tolist(),mouth=mo.tolist()); m=(hl==i)&np.isfinite(hm); t=(W-b)@ax
    # the chin hangs below where the neck joins: in front the line between head and neck drops
    fr=(W-jw)@fw; cut=(ln-.07)-.055*ss(.02,.09,fr); hw=ss(-.022,.022,t-cut); nw=ss(-.035,.065,t)*ss(.20,.12,np.linalg.norm((W-b)-np.outer(t,ax),axis=1)); hi=J['H'][q]; HW[m,i*3+1]=hw[m]; HW[m,i*3]=(np.maximum(nw,hw)-hw)[m]
    # jaw: below the mouth, in front
    lo=(W-mo)@ax; jb=c-ax*.030+fw*.012; bone('jaw_'+q,jb,'head_'+q); w=ss(.004,-.022,lo)*ss(.015,.055,(W-c)@fw)*HW[:,i*3+1]; HW[:,i*3+2]=w; HW[:,i*3+1]-=w
# ---- faces under the skin
P=[(0,445,165),(0,485,360),(0,593,515),(315,489,656),(0,452,762),(0,672,788),(315,434,856),(315,410,685),(315,335,330),(315,442,99),(315,300,742),(270,415,125),(270,375,525),(270,364,848),(225,472,678),(135,525,382)]; FC=np.zeros((n,len(P))); nor={}
for i,(a,x,y) in enumerate(P):
    q=[ray(a,x+55*math.cos(t),y-12+60*math.sin(t))[0] for t in np.linspace(0,6.283,12,endpoint=False)]; q=np.array([p for p in q if p is not None]); md=np.median(q,0); q=q[np.linalg.norm(q-md,axis=1)<.13]; c=q.mean(0); vdir=ray(a,x,y)[1]; cn=c*[1,1,0]; cn/=np.linalg.norm(cn); nn=(vdir+cn); nn/=np.linalg.norm(nn); nor['face_%02d'%(i+1)]=nn.tolist(); bone('face_%02d'%(i+1),c-nn*.03,None); r=np.linalg.norm(W-c,axis=1); FC[:,i]=ss(.185,.055,r)*ss(-.16,-.05,(W-c)@nn)
# ---- hands, and the arms they're on the end of
Hn=[(45,(465,140),(522,186),(646,331)),(270,(523,159),(476,165),(357,258)),(270,(549,335),(512,356),None),(0,(430,352),(398,362),None),(45,(646,455),(594,409),None),(45,(542,559),(625,538),(667,507)),(270,(533,553),(533,480),(409,346)),(180,(455,160),(409,197),(300,254)),(180,(621,445),(559,455),(455,538))]
HA=np.zeros((n,len(Hn)*2)); hinfo={}
def cap(p,q,r0,r1,ext=0): v=q-p; L=np.linalg.norm(v); t=np.clip((W-p)@v/L/L,-ext,1+ext); return np.linalg.norm(W-(p+np.outer(t,v)),axis=1),t
for i,(a,h,w,el) in enumerate(Hn):
    ph,vd=ray(a,*h); pw,_=ray(a,*w); ph=ph-vd*.012; pw=pw-vd*.022; tip=ph+(ph-pw)/np.linalg.norm(ph-pw)*.085; bone('hand_%02d'%(i+1),pw,None); D,t=cap(pw,tip,0,0); HA[:,i*2]=ss(.150,.045,D)*ss(-.05,.20,t+.10); hinfo['hand_%02d'%(i+1)]=dict(tip=tip.tolist(),out=vd.tolist())
    if el: pe,_=ray(a,*el); pe=pe-vd*.035; bone('arm_%02d'%(i+1),pe,None); D,t=cap(pe,pw,0,0); HA[:,i*2+1]=ss(.105,.062,D)*ss(-.12,.22,t)*(1-HA[:,i*2]); par['hand_%02d'%(i+1)]='arm_%02d'%(i+1)
# ---- all of it together: what's most particular wins
names=['robe_%02d'%(i+1) for i in range(4)]+['skirt_%02d_%d'%(s,j+1) for s in range(NS) for j in range(3)]+['foot_%02d'%(i+1) for i in range(len(cs))]+[p+'_'+q for q in hk for p in('neck','head','jaw')]+['face_%02d'%(i+1) for i in range(len(P))]+[x for i in range(len(Hn)) for x in('hand_%02d'%(i+1),'arm_%02d'%(i+1))]
M=np.concatenate([b4*(1-np.minimum(SK.sum(1),1))[:,None],SK],1); 
def over(M,X): s=X.sum(1); k=np.maximum(s,1); X=X/k[:,None]; return np.concatenate([M*(1-np.minimum(s,1))[:,None],X],1)
M=over(M,FW); M=over(M,HW); fs=FC.sum(1); M=over(M,FC*.9); M=over(M,HA)
for _ in range(3): M=.5*M+.5*(Av@M)
keep=[i for i,q in enumerate(names) if q in bones]; M=M[:,keep]; names=[names[i] for i in keep]
o=np.argsort(-M,1)[:,:8]; w=np.take_along_axis(M,o,1); w[w<.004]=0; w/=w.sum(1,keepdims=True)
for q in bones:                                  # faces and arms ride on the strip of cloth they're in
    if par[q] is None and q!='root':
        p=bones[q]; i=kd.query(p)[1]; c=[(M[i,j],names[j]) for j in range(len(names)) if names[j].startswith(('robe','skirt'))]; par[q]=max(c)[1]
np.savez('v_rig.npz',ix=o,w=w); json.dump(dict(names=names,bones={k:v.tolist() for k,v in bones.items()},par=par,face=face,nor=nor,hands=hinfo),open('v_bones.json','w')); print(len(bones),'bones',{q:par[q] for q in bones if q.startswith(('face','arm'))})
