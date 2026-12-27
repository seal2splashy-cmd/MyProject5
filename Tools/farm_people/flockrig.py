"""The Flock: a sheep's worth of lung. Its own rig: two halves of a back, a neck, a head, and four legs with a knee each.
   flockrig.py  -> out/SKM_AH_F_Flock.fbx. Reads in/FlockF.glb (flock0.py: turned to face -Y). +X is its left"""
import bpy,numpy as np
from mathutils import Vector as V,Matrix
from scipy.sparse import coo_matrix,diags
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/FlockF.glb'); o=[q for q in bpy.data.objects if q.type=='MESH'][0]; o.data.transform(o.matrix_world); o.parent=None; o.matrix_world=Matrix()
for e in list(bpy.data.objects):
    if e is not o: bpy.data.objects.remove(e)
me=o.data; n=len(me.vertices); X=np.zeros(n*3); me.vertices.foreach_get('co',X); X=X.reshape(-1,3)
_,first,un=np.unique(np.round(X,5),axis=0,return_index=True,return_inverse=True); un=un.ravel(); C=X[first]; m_=len(C); E=np.zeros(len(me.edges)*2,int); me.edges.foreach_get('vertices',E); E=un[E.reshape(-1,2)]; E=E[E[:,0]!=E[:,1]]
LEG=dict(leg_1=((.15,-.31,.47),(.158,-.348,.26),(.178,-.390,.08)),leg_2=((-.16,-.25,.47),(-.167,-.280,.26),(-.170,-.315,.08)),leg_3=((.16,.27,.47),(.164,.362,.27),(.176,.338,.08)),leg_4=((-.165,.32,.47),(-.170,.402,.27),(-.180,.385,.08)))
B={'root':((0,0,.62),None),'front':((0,-.20,.66),'root'),'back':((0,.20,.64),'root'),'neck':((.03,-.36,.78),'front'),'head':((-.04,-.48,.86),'neck')}
for k,(a,b,c) in LEG.items(): B[k+'_1']=(a,'front' if k in('leg_1','leg_2') else 'back'); B[k+'_2']=(b,k+'_1'); B[k+'_3']=(c,k+'_2')
N=list(B); J={k:i for i,k in enumerate(N)}; W=np.zeros((m_,len(N))); sm=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
f=sm(.10,-.30,C[:,1]); b=sm(-.10,.30,C[:,1]); W[:,J['front']]=f; W[:,J['back']]=b; W[:,J['root']]=np.maximum(0,1-f-b); W/=W.sum(1)[:,None]
def lay(D,m):
    global W
    W*=(1-m)[:,None]
    for k,v in D.items(): W[:,J[k]]+=m*v
a=np.array(B['neck'][0]); h=np.array((-.09,-.57,.86)); u=(h-a)/np.linalg.norm(h-a); t=(C-a)@u; up=C[:,2]>.60
lay({'neck':1.},sm(-.10,.10,t)*sm(.56,.68,C[:,2])); lay({'head':1.},sm(.09,.17,t)*(C[:,2]>.68))
D=[]
for k,(p,q,r) in LEG.items(): p,q,r=map(np.array,(p,q,r)); z=np.clip(C[:,2],0,.47); L=np.where((z>q[2])[:,None],q+(p-q)*((z-q[2])/(p[2]-q[2]))[:,None],r+(q-r)*((z-r[2])/(q[2]-r[2]))[:,None]); D.append(np.linalg.norm(C-L,axis=1))
D=np.array(D); best=D.argmin(0)
for i,k in enumerate(LEG):
    q,r=np.array(LEG[k][1]),np.array(LEG[k][2]); m=(best==i)*np.maximum(sm(.40,.34,C[:,2])*(D[i]<.13),sm(.50,.38,C[:,2])*sm(.12,.06,D[i])); two=sm(q[2]+.05,q[2]-.05,C[:,2]); th=sm(r[2]+.035,r[2]-.02,C[:,2]); lay({k+'_1':1-two,k+'_2':two*(1-th),k+'_3':two*th},m)
A=coo_matrix((np.ones(len(E)*2),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(m_,m_)).tocsr(); A=diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
for _ in range(8): W=.45*W+.55*(A@W)
W[W<.02]=0; ix=np.argsort(-W,axis=1)[:,:4]; K_=np.zeros_like(W); np.put_along_axis(K_,ix,np.take_along_axis(W,ix,1),1); W=(K_/K_.sum(1)[:,None])[un]
S=bpy.context.scene; S.unit_settings.scale_length=.01; me.transform(Matrix.Scale(100,4)); ad=bpy.data.armatures.new('Rig'); ar=bpy.data.objects.new('Rig',ad); S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT')
for k,(p,q) in B.items(): e=ad.edit_bones.new(k); e.head=V(p)*100; e.tail=V(p)*100+V((0,0,4)); e.parent=ad.edit_bones[q] if q else None
bpy.ops.object.mode_set(mode='OBJECT'); [setattr(m,'name','flock') for m in me.materials]
for k in N:
    g=o.vertex_groups.new(name=k); w=W[:,J[k]]
    for i in np.nonzero(w)[0]: g.add([int(i)],float(w[i]),'REPLACE')
o.parent=ar; o.modifiers.new('a','ARMATURE').object=ar; o.name='SKM_AH_F_Flock'; bpy.ops.wm.save_as_mainfile(filepath='out/flock.blend'); bpy.ops.object.select_all(action='SELECT'); bpy.context.view_layer.objects.active=ar
bpy.ops.export_scene.fbx(filepath='out/%s.fbx'%o.name,use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True); print('OK',n,len(me.polygons))
# a look at it bent
import math,PIL.Image as I
S.render.engine='CYCLES'; S.cycles.samples=12; S.cycles.use_denoising=True; S.render.resolution_x=S.render.resolution_y=520; S.view_settings.view_transform='Standard'; w=bpy.data.worlds.new('w'); S.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.6,.6,.62,1); l=bpy.data.lights.new('l','SUN'); l.energy=2.2; lo=bpy.data.objects.new('l',l); lo.rotation_euler=(.8,.3,.5); S.collection.objects.link(lo); k=bpy.data.objects.new('c',bpy.data.cameras.new('c')); S.collection.objects.link(k); S.camera=k; k.data.type='ORTHO'; k.data.ortho_scale=150; k.data.clip_end=5000; out=[]
P=[{},dict(leg_1_1=(-30,0),leg_1_2=(40,0),leg_4_1=(-25,0),leg_4_2=(30,0),leg_2_1=(25,0),leg_3_1=(28,0),neck=(18,0)),dict(neck=(45,20),head=(25,25),front=(8,8),back=(-8,-8)),dict(neck=(-25,0),head=(-20,0),leg_1_1=(-55,0),leg_2_1=(-55,0),leg_1_2=(70,0),leg_2_2=(70,0),leg_3_1=(30,0),leg_4_1=(30,0),root=(-16,0))]
for p in P:
    for b in ar.pose.bones: b.matrix_basis=Matrix()
    bpy.context.view_layer.update()
    for q in N:
        if q in p: b=ar.pose.bones[q]; r=(Matrix.Rotation(math.radians(p[q][1]),4,'Z')@Matrix.Rotation(math.radians(p[q][0]),4,'X')); m=b.matrix.copy(); c=Matrix.Translation(m.to_translation()); b.matrix=c@r@c.inverted()@m; bpy.context.view_layer.update()
    for az in (35,100): d=V((math.sin(math.radians(az)),-math.cos(math.radians(az)),.2)).normalized(); k.location=V((0,0,50))+d*900; k.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); S.render.filepath='/tmp/q.png'; bpy.ops.render.render(write_still=True); out.append(I.open('/tmp/q.png').convert('RGB').resize((400,400)))
im=I.new('RGB',(1600,800)); [im.paste(q,(i%4*400,i//4*400)) for i,q in enumerate(out)]; im.save('/tmp/flockpose.jpg',quality=88)
