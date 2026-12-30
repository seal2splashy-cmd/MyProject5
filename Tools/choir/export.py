"""welded mesh + bones + weights -> SKM_AH_Choir_<name>.fbx (cm). The Vestment: caps on two skulls, and its skin in eight pieces that come away"""
import bpy,sys,json,math,numpy as np; from mathutils import Vector,noise; from mathutils.bvhtree import BVHTree
from scipy.sparse import coo_matrix; from scipy.sparse.csgraph import dijkstra; from scipy.spatial import cKDTree
N=sys.argv[1]; NAME=dict(v='Vestment',b='Bellows',l='Listeners')[N]; z=np.load(N+'_weld.npz'); W,inv=z['W'],z['inv']; d=np.load(('v_lo' if N=='v' else N+'_fix')+'.npz'); I=d['I'].astype(int); U=d['U'].copy(); U[:,1]=1-U[:,1]; TI=inv[I]; k=(TI[:,0]!=TI[:,1])&(TI[:,1]!=TI[:,2])&(TI[:,0]!=TI[:,2]); T=TI[k]; UV=U[I[k]]; r=np.load(N+'_rig.npz'); J=json.load(open(N+'_bones.json')); ix,w=r['ix'],r['w']; names=J['names']; slot=np.zeros(len(T),int); slots=['skin']; col=np.ones((len(W),4)); col[:,1]=0
if N=='b': lu=[names.index('lung_l'),names.index('lung_r')]; col[:,1]=(np.isin(ix,lu)*w).sum(1)          # green: how much of it is lung
if N=='v':
    B=BVHTree.FromPolygons(W.tolist(),T.tolist()); vu=np.zeros((len(W),2)); vu[T.ravel()]=UV.reshape(-1,2)
    for q,az,px,py in(('A',0,180,195),('E',135,237,202)):
        a=math.radians(az); D=np.array(Vector((math.sin(a),-math.cos(a),.25)).normalized()); q0=Vector(D).to_track_quat('Z','Y'); o=np.array([0,0,2.2])+np.array(q0@Vector((1,0,0)))*((px-260)*.95/520)+np.array(q0@Vector((0,1,0)))*((260-py)*.95/520); hc=np.array(J['face'][q]['c']); s=.0025; m=24; A=lambda x,y:np.stack([np.ones_like(x),x,y,x*x,y*y,x*y],-1); i_,j_=np.mgrid[-m:m+1,-m:m+1]*s; rr=np.hypot(i_,j_)
        for turn_ in range(4):                       # square on to the hole, and in the middle of it
            Q=Vector(D).to_track_quat('Z','Y'); X,Y=np.array(Q@Vector((1,0,0))),np.array(Q@Vector((0,1,0))); H=np.full((2*m+1,)*2,np.nan)
            for i in range(-m,m+1):
                for j in range(-m,m+1): h=B.ray_cast(Vector(o+X*i*s+Y*j*s-D*((o-hc)@D)+D*.16),Vector(-D),.30); H[i+m,j+m]=(np.array(h[0])-hc)@D if h[0] else -.2
            ok=(rr>.020)&(rr<.055)&(H>.035); sel=ok.copy()
            for _ in range(5): c=np.linalg.lstsq(A(i_[sel],j_[sel]),H[sel],rcond=None)[0]; F=A(i_,j_)@c; e=H-F; t=np.percentile(np.abs(e[sel]),65); sel=ok&(np.abs(e)<max(t*1.6,.002))
            hole=(H<F-.006)&(rr<.045); o2=hc+(o-hc)-D*((o-hc)@D)+X*i_[hole].mean()+Y*j_[hole].mean(); p=o2+D*(A(np.array([i_[hole].mean()]),np.array([j_[hole].mean()]))@c)[0]; 
            if turn_<3: D=(p-hc)/np.linalg.norm(p-hc); o=p
        need=(H<F-.0015)&(rr<.052); lab=__import__('scipy.ndimage',fromlist=['x']); l_,_=lab.label(need); need=l_==np.bincount(l_[hole&need]).argmax(); need=lab.binary_dilation(lab.binary_fill_holes(need),iterations=2)
        id_=-np.ones(H.shape,int); V=[]; 
        for i,j in zip(*np.where(need)): id_[i,j]=len(W)+len(V); e=(~need[max(i-1,0):i+2,max(j-1,0):j+2]).any(); V.append(hc+(o-hc)-D*((o-hc)@D)+X*i_[i,j]+Y*j_[i,j]+D*(F[i,j]-(.0012 if e else -.0003)))
        f=[]
        for i in range(2*m):
            for j in range(2*m):
                g_=[id_[i,j],id_[i+1,j],id_[i+1,j+1],id_[i,j+1]]
                if min(g_)>=0: f+=[[g_[0],g_[1],g_[2]],[g_[0],g_[2],g_[3]]]
        kd=cKDTree(W); ring=np.where(ok&(H>F-.002))[0:2]; p=hc+(o-hc)-D*((o-hc)@D)+X*i_[ring[0][0],ring[1][0]]+Y*j_[ring[0][0],ring[1][0]]+D*H[ring[0][0],ring[1][0]]; cu=vu[kd.query(p)[1]]; nv=len(V); W=np.concatenate([W,V]); vu=np.concatenate([vu,np.tile(cu,(nv,1))]); T=np.concatenate([T,f]); UV=np.concatenate([UV,np.tile(cu,(len(f),3,1))]); slot=np.concatenate([slot,np.zeros(len(f),int)]); hb=names.index('head_'+q); ix=np.concatenate([ix,np.tile([hb]+[0]*7,(nv,1))]); w=np.concatenate([w,np.tile([1.]+[0]*7,(nv,1))]); col=np.concatenate([col,np.tile([1,0,1,1],(nv,1))]); print('cap',q,nv,'over a hole',np.nanmin((H-F)[rr<.02]).round(3))
    # eight pieces: four sides, two heights, with edges nobody would have cut
    C=W[T].mean(1); nz=np.array([[noise.noise(Vector(c*3.2)),noise.noise(Vector(c*3.2+7)),noise.noise(Vector(c*11))] for c in C]); an=(np.arctan2(C[:,1],C[:,0])/(2*math.pi)+.125+nz[:,0]*.055+nz[:,2]*.012)%1; hi=C[:,2]+nz[:,1]*.16+nz[:,2]*.03; side=(an*4).astype(int)%4; band=np.where(hi>1.22,1,0); ft=[i for i,q in enumerate(names) if q.startswith(('foot','head','jaw','neck'))]; own=(np.isin(ix,ft)*w).sum(1); on=(hi>.36)&(C[:,2]<1.93)&(own[T].max(1)<.25); slot=np.where(on,1+side+4*band,0); slots=['skin']+['piece_%d'%i for i in range(8)]
    # how far in from the edge of its piece: 0 at the edge, 1 in the middle (green)
    E=np.concatenate([T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]); L=np.linalg.norm(W[E[:,0]]-W[E[:,1]],axis=1)+1e-7; G=coo_matrix((L,(E[:,0],E[:,1])),shape=(len(W),)*2).tocsr(); mn=np.full(len(W),99); mx=np.full(len(W),-1); np.minimum.at(mn,T.ravel(),np.repeat(slot,3)); np.maximum.at(mx,T.ravel(),np.repeat(slot,3)); ed=np.where((mn!=mx)&(mx>=0))[0]; dist=dijkstra(G,directed=False,indices=ed,min_only=True)
    for s in range(1,9): v=np.unique(T[slot==s]); q=dist[v]; q=np.where(np.isfinite(q),q,0); col[v,1]=np.clip(q/np.percentile(q,97),0,1); print('piece',s-1,len(v),'%.2f m'%np.percentile(q,97))
    col[ed,1]=0
bpy.ops.wm.read_factory_settings(use_empty=True); S=bpy.context.scene; S.unit_settings.scale_length=.01; me=bpy.data.meshes.new(NAME); me.from_pydata((W*100).tolist(),[],T.tolist()); [me.materials.append(bpy.data.materials.new(s)) for s in slots]; me.polygons.foreach_set('material_index',slot.tolist()); me.polygons.foreach_set('use_smooth',[True]*len(T)); u=me.uv_layers.new(name='UV'); u.data.foreach_set('uv',UV.reshape(-1).astype(np.float32)); c=me.color_attributes.new('Col','FLOAT_COLOR','POINT'); c.data.foreach_set('color',col.reshape(-1).astype(np.float32)); me.color_attributes.active_color=c; me.update(); o=bpy.data.objects.new('SKM_AH_Choir_'+NAME,me); S.collection.objects.link(o)
ad=bpy.data.armatures.new('Rig'); ar=bpy.data.objects.new('Rig',ad); S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT')
todo=list(J['bones']); made=set()
while todo:
    for q in list(todo):
        p=J['par'][q]
        if p is None or p in made: b=ad.edit_bones.new(q); b.head=[x*100 for x in J['bones'][q]]; b.tail=b.head+Vector((0,0,4)); b.parent=ad.edit_bones[p] if p else None; made.add(q); todo.remove(q)
bpy.ops.object.mode_set(mode='OBJECT'); gs=[o.vertex_groups.new(name=q) for q in names]
for j in range(8):
    for g in np.unique(ix[:,j]):
        m=(ix[:,j]==g)&(w[:,j]>0)
        for val in np.unique((w[m,j]*200).round().astype(int)):
            if val>0: gs[g].add(np.where(m&((w[:,j]*200).round().astype(int)==val))[0].tolist(),val/200,'ADD')
o.parent=ar; o.modifiers.new('a','ARMATURE').object=ar; bpy.ops.object.select_all(action='SELECT'); f='out/SKM_AH_Choir_%s.fbx'%NAME; import os; os.makedirs('out',exist_ok=True)
bpy.ops.export_scene.fbx(filepath=f,use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',colors_type='LINEAR',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True); print(f,os.path.getsize(f)//1000000,'MB',len(T),'tris'); bpy.ops.wm.save_as_mainfile(filepath=N+'_out.blend')
