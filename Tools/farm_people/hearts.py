import bpy,numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
bpy.ops.wm.open_mainfile(filepath='out/orchard.blend'); o=[o for o in bpy.data.objects if o.type=='MESH'][0]; me=o.data; n=len(me.vertices); X=np.array([v.co[:] for v in me.vertices]); im=max(bpy.data.images,key=lambda i:i.size[0] if 'n' not in '' else 0)
from PIL import Image; T=np.asarray(Image.open('/mnt/user-data/outputs/pcdev/farm/T_Orchard_bc.jpg').convert('RGB')).astype(float)/255; h,w,_=T.shape
uv=np.zeros(len(me.loops)*2); me.uv_layers.active.data.foreach_get('uv',uv); uv=uv.reshape(-1,2); lv=np.zeros(len(me.loops),int); me.loops.foreach_get('vertex_index',lv); c=T[((1-uv[:,1])%1*(h-1)).astype(int),(uv[:,0]%1*(w-1)).astype(int)]; col=np.zeros((n,3)); cnt=np.zeros(n); np.add.at(col,lv,c); np.add.at(cnt,lv,1); col/=np.maximum(cnt,1)[:,None]
red=(col[:,0]>1.9*col[:,1])&(col[:,0]>.22)&(X[:,2]>120)
_,f,un=np.unique(np.round(X,2),axis=0,return_index=True,return_inverse=True); un=un.ravel(); E=np.zeros(len(me.edges)*2,int); me.edges.foreach_get('vertices',E); E=un[E.reshape(-1,2)]; r=red[f]; e=E[r[E[:,0]]&r[E[:,1]]]; nc,cl=connected_components(coo_matrix((np.ones(len(e)),(e[:,0],e[:,1])),(len(f),len(f))),False); s=np.bincount(cl); C=X[f]; VG=[g.name for g in o.vertex_groups]; H=[]
for b in np.argsort(-s)[:70]:
    P=C[cl==b]
    if s[b]<18: continue
    ext=P.max(0)-P.min(0)
    if ext.max()>60: print('big',ext,s[b]); continue
    vs=[f[i] for i in np.nonzero(cl==b)[0][:12]]; bw={}
    for v in vs:
        for g in me.vertices[v].groups: bw[VG[g.group]]=bw.get(VG[g.group],0)+g.weight
    H.append((ext.max(),(P.max(0)+P.min(0))/2,max(bw,key=bw.get),P))
H.sort(key=lambda q:-q[0]); print('N',len(H)); K=[]
for r_,c,b,p_ in H:
    if all(np.linalg.norm(c-k[1])>22 for k in K): K.append((r_,c,b,p_))
print(len(K)); print('HH',' '.join('{ TEXT("%s"), %.0f.f, %.0f.f, %.0f.f, %.0f.f },'%(b,c[0],-c[1],c[2],r_/2) for r_,c,b,p_ in K[:20]))

import pickle; pickle.dump([(float(r_),c.tolist(),b,p_.tolist()) for r_,c,b,p_ in K[:20]],open('hearts.pkl','wb'))
