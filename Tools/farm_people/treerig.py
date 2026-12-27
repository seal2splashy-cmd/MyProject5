"""The Orchard: a crown in ten boughs of three bones, a trunk that sways, and a face.
   treerig.py -> ../qfoes/out/SKM_AH_F_Orchard.fbx. Reads out/orchard0.blend. Faces -Y; +X is its left. Boughs l1..l5, r1..r5 from the lowest up"""
import bpy,numpy as np,math
from mathutils import Vector as V,Matrix
from scipy.sparse import coo_matrix,diags
from scipy.sparse.csgraph import connected_components,dijkstra
from scipy.sparse.linalg import splu
from scipy.spatial import cKDTree
bpy.ops.wm.open_mainfile(filepath='out/orchard0.blend'); o=[o for o in bpy.data.objects if o.type=='MESH'][0]; me=o.data; me.transform(o.matrix_world); o.parent=None; o.matrix_world=Matrix()
for e in list(bpy.data.objects):
    if e is not o: bpy.data.objects.remove(e)
n=len(me.vertices); X=np.array([v.co[:] for v in me.vertices]); _,first,un=np.unique(np.round(X,4),axis=0,return_index=True,return_inverse=True); un=un.ravel(); C=X[first]; m=len(C); E=np.zeros(len(me.edges)*2,int); me.edges.foreach_get('vertices',E); E=un[E.reshape(-1,2)]; E=E[E[:,0]!=E[:,1]]
# loose hearts hang from whatever's nearest
nc,cl=connected_components(coo_matrix((np.ones(len(E)),(E[:,0],E[:,1])),(m,m)),False); main=np.bincount(cl).argmax(); T=cKDTree(C[cl==main]); ids=np.nonzero(cl==main)[0]; ext=[]
for c in range(nc):
    if c!=main: v=np.nonzero(cl==c)[0]; d,i=T.query(C[v]); k=d.argmin(); ext.append((v[k],ids[i[k]]))
E=np.r_[E,np.array(ext)]; L=np.maximum(np.linalg.norm(C[E[:,0]]-C[E[:,1]],axis=1),1e-4); G=coo_matrix((np.r_[L,L],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),(m,m)).tocsr()
trunk=(abs(C[:,0])<.42)&(C[:,2]<2.9)|(C[:,2]<1.25); d=dijkstra(G,indices=np.nonzero(trunk)[0],min_only=True); d[~np.isfinite(d)]=0; print('far',d.max())
ph=np.degrees(np.arctan2(C[:,2]-2.15,np.maximum(abs(C[:,0])-.25,.02))); side=np.where(C[:,0]>0,0,1); EDGE=[-90,-8,14,34,57,181]
# tips: the furthest anybody gets, one every half metre
left=(d>.75); tips=[]; q=np.where(left,d,-1.)
while q.max()>.75: i=int(q.argmax()); tips.append(i); q[np.linalg.norm(C-C[i],axis=1)<.33]=-1
lab=np.array([side[i]*5+int(np.searchsorted(EDGE,ph[i])-1) for i in tips]); print('tips',len(tips),np.bincount(lab,minlength=10))
seed=np.full(m,-2); seed[trunk]=-1
tt=cKDTree(C[tips]); near,which=tt.query(C); s=(near<.14)&(d>.6); seed[s]=lab[which[s]]
w=1/np.maximum(L,.004); Lp=coo_matrix((np.r_[w,w],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),(m,m)).tocsr(); Lp=diags(np.asarray(Lp.sum(1)).ravel()+1e-6)-Lp; fr=seed==-2; fx=~fr; B0=np.zeros((fx.sum(),11)); B0[np.arange(fx.sum()),np.where(seed[fx]<0,10,seed[fx])]=1
S_=splu(Lp[fr][:,fr].tocsc()).solve(-(Lp[fr][:,fx]@B0)); F=np.zeros((m,11)); F[fx]=B0; F[fr]=np.maximum(S_,0); g=F[:,:10]; g=g**2; g=g/np.maximum(g.sum(1)[:,None],1e-9)
# two boughs grown into each other come apart where they touch
own_=g.argmax(1); far=d>.62; hard=np.zeros_like(g); hard[np.arange(m),own_]=1; mix=np.clip((d-.45)/.2,0,1)[:,None]; g=g*(1-mix)+hard*mix; bad=far[E[:,0]]&far[E[:,1]]&(own_[E[:,0]]!=own_[E[:,1]]); E=E[~bad]; print('apart',int(bad.sum()))
sm=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
N=['root','trunk','face']; P={'root':((0,0,.6),None),'trunk':((0,.05,1.45),'root'),'face':((0,-.15,2.45),'trunk')}; W=np.zeros((m,33)); W[:,1]=sm(1.1,2.1,C[:,2]); W[:,0]=1-W[:,1]
fc=sm(.52,.26,np.linalg.norm((C-np.array((0,-.55,2.62)))/np.array((.85,1.,1.25)),axis=1)); W*=(1-fc)[:,None]; W[:,2]+=fc
own=sm(.0,.45,d); H=.45
for k in range(10):
    s='l%d'%(k+1) if k<5 else 'r%d'%(k-4); mm=g[:,k]>.6; dm=np.percentile(d[mm],98); at=lambda f:C[mm&(abs(d-f*dm)<.09)].mean(0); a,b,c=at(.10),at(.40),at(.70); N+=[s+'_1',s+'_2',s+'_3']; P[s+'_1']=(a,'trunk'); P[s+'_2']=(b,s+'_1'); P[s+'_3']=(c,s+'_2'); print(s,round(dm,2),int(mm.sum()),a.round(2),b.round(2),c.round(2))
    t=d/dm; two=sm(.26,.54,t); th=sm(.56,.84,t); share=own*g[:,k]; W[:,3+3*k]+=share*(1-two); W[:,4+3*k]+=share*two*(1-th); W[:,5+3*k]+=share*two*th
W[:,:3]*=(1-own)[:,None]; W/=W.sum(1)[:,None]
A=coo_matrix((np.ones(len(E)*2),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),(m,m)).tocsr(); A=diags(1/np.asarray(A.sum(1)).ravel())@A
for _ in range(10): W=.4*W+.6*(A@W)
# a heart goes round in one piece
im=next(i for i in bpy.data.images if i.size[0]>100)
import os,pickle
if os.path.exists('/home/claude/qfoes/hearts.pkl'):
    HT=pickle.load(open('/home/claude/qfoes/hearts.pkl','rb')); tr=cKDTree(C*100); W=np.c_[W,np.zeros((m,len(HT)))]
    for i,(r_,c,b,p_) in enumerate(HT):
        dd,jj=tr.query(np.array(p_)); jj=jj[dd<.05]; W[jj]=0; W[jj,33+i]=1; N.append('h%02d'%i); P['h%02d'%i]=(np.array(c)/100+np.array((0,0,r_/200)),b)
W[W<.02]=0; ix=np.argsort(-W,axis=1)[:,:4]; K=np.zeros_like(W); np.put_along_axis(K,ix,np.take_along_axis(W,ix,1),1); W=(K/K.sum(1)[:,None])[un]
import bmesh
CF=[p.index for p in me.polygons if all(far[un[v]] for v in p.vertices) and len({int(own_[un[v]]) for v in p.vertices})>1]; print('faces cut',len(CF))
S=bpy.context.scene; S.unit_settings.scale_length=.01; me.transform(Matrix.Scale(100,4)); ad=bpy.data.armatures.new('Rig'); ar=bpy.data.objects.new('Rig',ad); S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT')
for k in N: p,q=P[k]; e=ad.edit_bones.new(k); e.head=V(p)*100; e.tail=V(p)*100+V((0,0,8)); e.parent=ad.edit_bones[q] if q else None
bpy.ops.object.mode_set(mode='OBJECT'); [setattr(q,'name','orchard') for q in me.materials]; me.polygons.foreach_set('use_smooth',[True]*len(me.polygons))
for j,k in enumerate(N):
    vg=o.vertex_groups.new(name=k); w=W[:,j]
    for i in np.nonzero(w)[0]: vg.add([int(i)],float(w[i]),'REPLACE')
bm=bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table(); bmesh.ops.delete(bm,geom=[bm.faces[i] for i in CF],context='FACES'); bm.to_mesh(me); bm.free()
o.parent=ar; o.modifiers.new('a','ARMATURE').object=ar; o.name='SKM_AH_F_Orchard'; bpy.ops.wm.save_as_mainfile(filepath='/home/claude/qfoes/out/orchard.blend'); bpy.ops.object.select_all(action='SELECT'); bpy.context.view_layer.objects.active=ar
bpy.ops.export_scene.fbx(filepath='/home/claude/qfoes/out/%s.fbx'%o.name,use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True); print('OK')
import PIL.Image as I
S.render.engine='CYCLES'; S.cycles.samples=12; S.cycles.use_denoising=True; S.render.resolution_x=S.render.resolution_y=640; S.view_settings.view_transform='Standard'; w=bpy.data.worlds.new('w'); S.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.6,.6,.62,1); l=bpy.data.lights.new('l','SUN'); l.energy=2.2; lo=bpy.data.objects.new('l',l); lo.rotation_euler=(.8,.3,.5); S.collection.objects.link(lo); k=bpy.data.objects.new('c',bpy.data.cameras.new('c')); S.collection.objects.link(k); S.camera=k; k.data.type='ORTHO'; k.data.ortho_scale=600; k.data.clip_end=9000; out=[]
def turn(q,ax,deg): b=ar.pose.bones[q]; r=Matrix.Rotation(math.radians(deg),4,ax); M=b.matrix.copy(); c=Matrix.Translation(M.to_translation()); b.matrix=c@r@c.inverted()@M; bpy.context.view_layer.update()
for p in (0,1,2):
    for b in ar.pose.bones: b.matrix_basis=Matrix()
    bpy.context.view_layer.update()
    if p==1:
        for a,q in (('l1',1.),('l2',1.),('l3',.7),('l4',.4),('l5',.2)): turn(a+'_1','Z',-45*q); turn(a+'_1','Y',18*q); turn(a+'_2','Z',-35*q); turn(a+'_3','Z',-20*q)
        for a in ('r3','r4'): turn(a+'_1','Y',-14); turn(a+'_2','Y',-10)
        turn('face','Z',18)
    if p==2:
        for s,q in (('l',1),('r',-1)):
            for i in range(1,6): turn('%s%d_1'%(s,i),'Y',(8+3*i)*q); turn('%s%d_2'%(s,i),'Y',16*q); turn('%s%d_3'%(s,i),'Y',18*q)
        turn('trunk','X',9); turn('face','X',10)
    for d_ in (V((.0,-1,.1)),V((.8,-1,.35))): d_.normalize(); k.location=V((0,0,200))+d_*1500; k.rotation_euler=(-d_).to_track_quat('-Z','Y').to_euler(); S.render.filepath='/tmp/q.png'; bpy.ops.render.render(write_still=True); out.append(I.open('/tmp/q.png').convert('RGB'))
im=I.new('RGB',(1920,1280)); [im.paste(q,(i//2*640,i%2*640)) for i,q in enumerate(out)]; im.save('/tmp/treepose.jpg',quality=88)
