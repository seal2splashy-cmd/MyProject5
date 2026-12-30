"""quadrig.py Shuck|Hush  -> out/SKM_AH_A_<name>.fbx   something on four legs, facing -Y. +X is its left. (flockrig.py, grown up: a tail, a jaw)"""
import bpy,sys,math,numpy as np
from mathutils import Vector as V,Matrix
from scipy.sparse import coo_matrix,diags
name=sys.argv[1]
# leg: hip, knee, ankle. front pair 1 (left) 2 (right), back pair 3 4
D=dict(
 Shuck=dict(leg=dict(leg_1=((.17,-.58,1.12),(.165,-.575,.50),(.165,-.585,.13)),leg_2=((-.17,-.58,1.12),(-.165,-.575,.50),(-.165,-.585,.13)),leg_3=((.15,.42,1.12),(.16,.58,.52),(.16,.605,.13)),leg_4=((-.15,.42,1.12),(-.16,.58,.52),(-.16,.605,.13))),
  root=(0,0,1.22),front=(0,-.45,1.26),back=(0,.40,1.24),neck=(0,-.62,1.36),head=(0,-.86,1.50),snout=(0,-1.18,1.38),jaw=(0,-.98,1.33),jawtip=(0,-1.12,1.22),tail=[(0,.55,1.28),(0,.78,1.10),(0,.95,.85)],tailend=(0,1.18,.62),top=1.0,mid=(-.30,.30),r=.15,belly=.92,scale=1.),
 Hush=dict(leg=dict(leg_1=((.10,-.26,.92),(.075,-.265,.47),(.075,-.265,.12)),leg_2=((-.10,-.26,.92),(-.075,-.265,.47),(-.075,-.265,.12)),leg_3=((.12,.38,.90),(.12,.50,.55),(.12,.505,.12)),leg_4=((-.12,.38,.90),(-.12,.50,.55),(-.12,.505,.12))),
  root=(0,.05,.95),front=(0,-.20,.98),back=(0,.30,.98),neck=(0,-.26,1.10),head=(0,-.38,1.47),snout=(0,-.52,1.40),jaw=None,tail=[(0,.50,1.02)],tailend=(0,.54,.72),top=.80,mid=(-.16,.22),r=.11,belly=.78,scale=1.))[name]
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/%s.glb'%name); o=[q for q in bpy.data.objects if q.type=='MESH'][0]; o.data.transform(o.matrix_world); o.parent=None; o.matrix_world=Matrix()
for e in list(bpy.data.objects):
    if e is not o: bpy.data.objects.remove(e)
me=o.data; n=len(me.vertices); X=np.zeros(n*3); me.vertices.foreach_get('co',X); X=X.reshape(-1,3); [setattr(p,'use_smooth',True) for p in me.polygons]
_,first,un=np.unique(np.round(X,5),axis=0,return_index=True,return_inverse=True); un=un.ravel(); C=X[first]; m_=len(C); E=np.zeros(len(me.edges)*2,int); me.edges.foreach_get('vertices',E); E=un[E.reshape(-1,2)]; E=E[E[:,0]!=E[:,1]]
LEG=D['leg']; B={'root':(D['root'],None),'front':(D['front'],'root'),'back':(D['back'],'root'),'neck':(D['neck'],'front'),'head':(D['head'],'neck')}
if D['jaw']: B['jaw']=(D['jaw'],'head')
for i,t in enumerate(D['tail']): B['tail_%d'%(i+1)]=(t,'back' if i==0 else 'tail_%d'%i)
for k,(a,b,c) in LEG.items(): B[k+'_1']=(a,'front' if k in('leg_1','leg_2') else 'back'); B[k+'_2']=(b,k+'_1'); B[k+'_3']=(c,k+'_2')
N=list(B); J={k:i for i,k in enumerate(N)}; W=np.zeros((m_,len(N))); sm=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
f=sm(D['mid'][1]*.5,D['mid'][0],C[:,1]); b=sm(D['mid'][0]*.5,D['mid'][1],C[:,1]); W[:,J['front']]=f; W[:,J['back']]=b; W[:,J['root']]=np.maximum(0,1-f-b); W/=W.sum(1)[:,None]
def lay(Q,m):
    global W
    W*=(1-m)[:,None]
    for k,v in Q.items(): W[:,J[k]]+=m*v
a=np.array(D['neck']); h=np.array(D['head']); L=np.linalg.norm(h-a); u=(h-a)/L; t=(C-a)@u; hi=C[:,2]>(a[2]-.45*L if name=='Shuck' else a[2]-.05)
lay({'neck':1.},sm(-.35*L,.45*L,t)*hi*(C[:,1]<D['front'][1]+ (.35 if name=='Hush' else .10)))
s=np.array(D['snout'])-h; ls=np.linalg.norm(s); s/=ls
th=(C-h)@u if name=='Hush' else (C-h)@s; lay({'head':1.},sm(-.10,.10,th)*(C[:,1]<h[1]+.25)*(C[:,2]>h[2]-(.55 if name=='Shuck' else .22)))
if D['jaw']:
    ja,jt=np.array(D['jaw']),np.array(D['jawtip']); dj=(jt-ja)/np.linalg.norm(jt-ja); up=np.array((0,dj[2],-dj[1])); up=up if up[2]>0 else -up; x=(C-ja)@dj; y=(C-ja)@up; lay({'jaw':1.},sm(-.03,.05,x)*sm(.055,.015,y)*(np.abs(C[:,0])<.10)*sm(-.22,-.14,y))
pts=[np.array(q) for q in D['tail']]+[np.array(D['tailend'])]
for i in range(len(D['tail'])):
    d=(pts[i+1]-pts[i]); l=np.linalg.norm(d); d/=l; x=(C-pts[i])@d; lay({'tail_%d'%(i+1):1.},sm(-.06,.08,x)*(C[:,1]>(pts[0][1]-.02))*(np.linalg.norm(C-pts[i],axis=1)<3)*((C[:,2]>D['belly']-.12) if i==0 else (C[:,1]>.68)))
Ds=[]
for k,(p,q,r) in LEG.items(): p,q,r=map(np.array,(p,q,r)); z=np.clip(C[:,2],0,p[2]); Lq=np.where((z>q[2])[:,None],q+(p-q)*((z-q[2])/(p[2]-q[2]))[:,None],r+(q-r)*((z-r[2])/(q[2]-r[2]))[:,None]); Ds.append(np.linalg.norm((C-Lq)*np.array((1,.9,1)),axis=1))
Ds=np.array(Ds); best=Ds.argmin(0); bel=D['belly']; r_=D['r']
for i,k in enumerate(LEG):
    p,q,r=[np.array(v) for v in LEG[k]]; near=C[:,1]<.72 if name=='Shuck' else np.ones(m_,bool); m=(best==i)*near*np.maximum(sm(bel-.06,bel-.22,C[:,2])*(Ds[i]<r_*1.35),sm(p[2]+.02,bel-.08,C[:,2])*sm(r_*1.25,r_*.6,Ds[i])); m=np.maximum(m,(best==i)*sm(r[2]+.10,r[2]+.02,C[:,2])*(Ds[i]<.34)); two=sm(q[2]+.09,q[2]-.09,C[:,2]); t3=sm(r[2]+.05,r[2]-.03,C[:,2]); lay({k+'_1':1-two,k+'_2':two*(1-t3),k+'_3':two*t3},m)
A=coo_matrix((np.ones(len(E)*2),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(m_,m_)).tocsr(); A=diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
jw=W[:,J['jaw']].copy() if D['jaw'] else None
for _ in range(14): W=.45*W+.55*(A@W)
if jw is not None: k=(jw>.9)|(( W[:,J['jaw']]>0)&(jw<.02)); W[k]*=(1-jw[k,None])/np.maximum(1-W[k][:,[J['jaw']]],1e-6); W[k,J['jaw']]=jw[k]
# what isn't joined on (locks of hair, links) goes with whatever it's nearest, in one piece
from scipy.sparse.csgraph import connected_components; from scipy.spatial import cKDTree
nc,cl=connected_components(coo_matrix((np.ones(len(E)),(E[:,0],E[:,1])),(m_,m_)),False); sz=np.bincount(cl); big=sz[cl]>2000; T=cKDTree(C[big]); Wb=W[big]
for c in np.unique(cl[~big]): q=np.nonzero(cl==c)[0]; d,i=T.query(C[q]); W[q]=Wb[i[d.argmin()]]
W[W<.02]=0; ix=np.argsort(-W,axis=1)[:,:4]; K_=np.zeros_like(W); np.put_along_axis(K_,ix,np.take_along_axis(W,ix,1),1); W=(K_/np.maximum(K_.sum(1),1e-9)[:,None])[un]
S=bpy.context.scene; S.unit_settings.scale_length=.01; me.transform(Matrix.Scale(100,4)); ad=bpy.data.armatures.new('Rig'); ar=bpy.data.objects.new('Rig',ad); S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT')
for k,(p,q) in B.items(): e=ad.edit_bones.new(k); e.head=V(p)*100; e.tail=V(p)*100+V((0,0,5)); e.parent=ad.edit_bones[q] if q else None
bpy.ops.object.mode_set(mode='OBJECT'); [setattr(m,'name','body') for m in me.materials]
for k in N:
    g=o.vertex_groups.new(name=k); w=W[:,J[k]]
    for i in np.nonzero(w)[0]: g.add([int(i)],float(w[i]),'REPLACE')
o.parent=ar; o.modifiers.new('a','ARMATURE').object=ar; o.name='SKM_AH_A_'+name; bpy.ops.wm.save_as_mainfile(filepath='out/%s.blend'%name); bpy.ops.object.select_all(action='SELECT'); bpy.context.view_layer.objects.active=ar
bpy.ops.export_scene.fbx(filepath='out/%s.fbx'%o.name,use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True); print('OK',name,n,len(me.polygons),{k:int((W[:,J[k]]>.5).sum()) for k in N})
import PIL.Image as I
S.render.engine='CYCLES'; S.cycles.samples=10; S.cycles.use_denoising=True; S.render.resolution_x=S.render.resolution_y=520; S.view_settings.view_transform='Standard'; w=bpy.data.worlds.new('w'); S.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.6,.6,.62,1); l=bpy.data.lights.new('l','SUN'); l.energy=2.2; lo=bpy.data.objects.new('l',l); lo.rotation_euler=(.8,.3,.5); S.collection.objects.link(lo); k=bpy.data.objects.new('c',bpy.data.cameras.new('c')); S.collection.objects.link(k); S.camera=k; k.data.type='ORTHO'; k.data.clip_end=9000; k.data.ortho_scale=290 if name=='Shuck' else 210; out=[]
P=[{},dict(leg_1_1=(-32,0),leg_1_2=(35,0),leg_2_1=(28,0),leg_2_2=(20,0),leg_3_1=(26,0),leg_3_2=(-10,0),leg_4_1=(-30,0),leg_4_2=(20,0),neck=(10,10),tail_1=(-18,0),tail_2=(-15,10)),dict(neck=(35,15),head=(20,20),jaw=(22,0),front=(6,6),back=(-6,-6),tail_1=(15,20)),dict(neck=(-20,-15),head=(-12,-20),jaw=(-10,0),leg_1_1=(-60,0),leg_2_1=(-50,0),leg_1_2=(70,0),leg_2_2=(55,0),leg_3_1=(25,0),leg_4_1=(28,0),root=(-14,0))]
for p in P:
    for b in ar.pose.bones: b.matrix_basis=Matrix()
    bpy.context.view_layer.update()
    for q in N:
        if q in p: b=ar.pose.bones[q]; r=(Matrix.Rotation(math.radians(p[q][1]),4,'Z')@Matrix.Rotation(math.radians(p[q][0]),4,'X')); m=b.matrix.copy(); c=Matrix.Translation(m.to_translation()); b.matrix=c@r@c.inverted()@m; bpy.context.view_layer.update()
    for az in (35,95): d=V((math.sin(math.radians(az)),-math.cos(math.radians(az)),.15)).normalized(); k.location=V((0,0,92))+d*900; k.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); S.render.filepath='/tmp/q.png'; bpy.ops.render.render(write_still=True); out.append(I.open('/tmp/q.png').convert('RGB').resize((440,440)))
im=I.new('RGB',(1760,880)); [im.paste(q,(i%4*440,i//4*440)) for i,q in enumerate(out)]; im.save('/tmp/quad_%s.jpg'%name,quality=88)
