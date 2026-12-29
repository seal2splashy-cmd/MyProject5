"""anyrig.py Omen|Announcer|Zero|Behind [render]  -> out/SKM_AH_L_<name>.fbx   things with their own bones. Facing -Y, +X is its left, metres. (quadrig.py, for any number of anything)
Every bone is where it turns, where it ends and how thick it is there; skin goes with whichever it's nearest for its thickness, then it's smoothed along the skin"""
import bpy,sys,math,os,numpy as np
from mathutils import Vector as V,Matrix
from scipy.sparse import coo_matrix,diags; from scipy.sparse.csgraph import connected_components; from scipy.spatial import cKDTree
name=sys.argv[1]
def both(n,par,a,b,r,**k): return [(n%'l',(par%'l') if '%' in par else par,a,b,r,k),(n%'r',(par%'r') if '%' in par else par,(-a[0],a[1],a[2]),(-b[0],b[1],b[2]),r,k)]
one=lambda n,par,a,b,r,**k:[(n,par,a,b,r,k)]
def omen():
    B=one('root',None,(0,.06,1.10),(0,.06,1.25),.15)+one('body','root',(0,.05,1.25),(0,.05,1.50),.17)+one('chest','body',(0,.05,1.55),(0,.03,1.82),.20)+one('head','chest',(0,.0,1.90),(0,-.05,2.04),.11)
    B+=both('ant_%s','head',(.04,-.08,2.06),(.28,-.02,2.31),.05,m=lambda C:C[:,2]>2.05)
    B+=both('arm_%s_1','chest',(.20,.02,1.80),(.28,.05,1.48),.055)+both('arm_%s_2','arm_%s_1',(.28,.05,1.48),(.235,-.18,1.24),.05)+both('arm_%s_3','arm_%s_2',(.235,-.18,1.24),(.23,-.18,.90),.08)
    B+=both('leg_%s_1','root',(.11,.06,1.08),(.145,.05,.72),.075)+both('leg_%s_2','leg_%s_1',(.145,.05,.72),(.20,.05,.24),.075)+both('leg_%s_3','leg_%s_2',(.20,.05,.24),(.26,-.06,.03),.13)
    up=lambda C:(C[:,1]>.075)&(np.abs(C[:,0])>.17)
    B+=both('wing_%s_1','chest',(.15,.11,1.86),(.50,.11,1.96),.20,m=up)+both('wing_%s_2','wing_%s_1',(.55,.11,1.97),(1.15,.11,2.05),.24,m=lambda C:up(C)&(C[:,2]>1.62))
    B+=both('fan_%s_1','chest',(.17,.12,1.68),(.45,.12,1.45),.17,m=up)+both('fan_%s_2','fan_%s_1',(.48,.12,1.44),(.80,.12,1.20),.24,m=lambda C:up(C)&(C[:,2]<1.72))
    B+=one('tail','root',(0,.17,1.45),(0,.17,.75),.10,m=lambda C:(C[:,1]>.10)&(np.abs(C[:,0])<.19)&(C[:,2]<1.45)); return B,26
def announcer():
    B=one('root',None,(0,0,1.95),(0,0,2.05),.21)+one('body','root',(0,0,2.20),(0,.0,2.42),.20)+one('chest','body',(0,.0,2.52),(0,.02,2.72),.21)+one('neck','chest',(0,.05,2.82),(0,.05,3.05),.13)+one('head','neck',(0,.08,3.12),(0,.06,3.32),.17)
    B+=one('throat','neck',(0,-.05,2.86),(0,-.07,3.10),.055,m=lambda C:C[:,1]<-.02)+one('tie','chest',(0,-.12,2.62),(0,-.19,2.12),.03,m=lambda C:C[:,1]<-.115)
    B+=both('arm_%s_1','chest',(.22,.03,2.72),(.60,.03,2.735),.075)+both('arm_%s_2','arm_%s_1',(.62,.03,2.735),(1.0,.03,2.715),.055)+both('arm_%s_3','arm_%s_2',(1.02,.03,2.71),(1.24,.03,2.70),.07)
    B+=both('leg_%s_1','root',(.14,-.03,1.84),(.30,-.06,1.27),.095)+both('leg_%s_2','leg_%s_1',(.30,-.06,1.25),(.50,.04,.25),.09)+both('leg_%s_3','leg_%s_2',(.51,.05,.17),(.62,-.22,.03),.12)
    B+=both('wire_%s','chest',(.16,.14,2.86),(.36,.24,2.98),.10,m=lambda C:(C[:,2]>2.80)&(np.abs(C[:,0])>.15)&(C[:,1]>.02)); return B,22
def zero():
    B=one('root',None,(0,.05,1.20),(0,.05,1.35),.42)+one('body','root',(0,.0,1.50),(0,.0,1.85),.47)+one('chest','body',(0,.08,2.05),(0,.10,2.36),.42)
    B+=one('neck','chest',(-.08,.12,2.52),(-.09,.11,2.62),.15)+one('head','neck',(-.10,.10,2.68),(-.10,.07,2.88),.16,m=lambda C:(C[:,0]<.055)&(C[:,2]>2.58))+one('jaw','head',(-.10,.06,2.78),(-.10,-.07,2.68),.075,m=lambda C:(C[:,1]<.05)&(C[:,2]<2.765)&(C[:,0]<.03))
    B+=one('twin','chest',(.20,.06,2.52),(.225,-.05,2.74),.16,m=lambda C:(C[:,0]>.045)&(C[:,2]>2.50))
    hi=lambda C:C[:,2]>2.26; B+=both('arm_%s_1','chest',(.46,.10,2.43),(.76,.09,2.42),.14,m=hi)+both('arm_%s_2','arm_%s_1',(.78,.09,2.42),(1.03,.06,2.42),.12)+both('arm_%s_3','arm_%s_2',(1.06,.06,2.42),(1.36,.03,2.32),.16)
    B+=both('low_%s_1','chest',(.54,.08,2.14),(.80,.05,1.88),.13,m=lambda C:np.abs(C[:,0])>.50)+both('low_%s_2','low_%s_1',(.82,.05,1.86),(1.06,.03,1.62),.12)+both('low_%s_3','low_%s_2',(1.09,.02,1.58),(1.20,-.03,1.28),.16)
    B+=both('leg_%s_1','root',(.34,.05,1.15),(.49,.03,.74),.20,m=lambda C:np.abs(C[:,0])>.12)+both('leg_%s_2','leg_%s_1',(.50,.03,.72),(.59,.10,.27),.16)+both('leg_%s_3','leg_%s_2',(.60,.12,.20),(.70,-.18,.05),.17)
    B+=one('robe','root',(0,.36,1.55),(0,.40,.80),.24,m=lambda C:(C[:,1]>.22)&(C[:,2]<1.6)); return B,30
def behind():
    B=one('root',None,(-.05,.55,1.45),(-.05,.55,1.6),.6)+one('body','root',(-.95,.6,1.5),(.85,.6,1.5),.72)
    L=[((.85,-.10,1.45),(1.24,-.88,.90),(.95,-1.50,.22),(.92,-1.9,.04)),((-.55,-.15,1.35),(-1.10,-.82,.88),(-1.17,-1.46,.22),(-1.2,-1.9,.04)),((1.25,.50,1.35),(1.90,.25,.98),(2.15,-.06,.22),(2.25,-.45,.04)),((-1.40,.42,1.35),(-1.98,.22,1.0),(-2.26,-.06,.22),(-2.35,-.45,.04)),((1.30,1.15,1.60),(2.42,1.70,1.20),(3.0,1.83,.22),(3.1,1.5,.04)),((-1.40,1.15,1.60),(-2.45,1.70,1.20),(-3.0,1.84,.22),(-3.1,1.5,.04)),((.40,1.25,1.15),(.86,1.72,.84),(1.17,1.47,.22),(1.2,1.15,.04)),((-.85,1.25,1.20),(-1.42,1.75,.86),(-1.88,1.68,.22),(-1.95,1.3,.04))]
    for i,(a,b,c,d) in enumerate(L,1): B+=one('leg_%d_1'%i,'body',a,b,.21)+one('leg_%d_2'%i,'leg_%d_1'%i,b,c,.18)+one('leg_%d_3'%i,'leg_%d_2'%i,c,d,.30,m=lambda C:C[:,2]<.36)
    for i,(x0,z0,x1,z1) in enumerate(((-1.15,1.85,-1.55,2.1),(-.70,2.12,-1.05,2.6),(-.28,2.15,-.35,2.7),(.20,2.15,.30,2.6),(.62,2.12,.85,2.6),(.98,1.95,1.35,2.25)),1): B+=one('back_%d'%i,'body',(x0,.62,z0),(x1,.65,z1),.24,m=lambda C:(C[:,1]>.40)&(C[:,1]<.90)&(C[:,2]>1.72+.55*np.clip(1.25-np.abs(C[:,0]+.03),0,.75)))
    B+=one('face_1','body',(-.13,-.02,1.62),(-.13,-.25,1.68),.17,m=lambda C:C[:,1]<-.02)+one('face_2','body',(.23,-.02,1.62),(.23,-.24,1.66),.17,m=lambda C:C[:,1]<-.02)+one('face_3','body',(.64,-.02,1.62),(.64,-.24,1.66),.19,m=lambda C:C[:,1]<-.02); return B,34
B,SMOOTH=dict(Omen=omen,Announcer=announcer,Zero=zero,Behind=behind)[name]()
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='light/%s.glb'%name); o=[q for q in bpy.data.objects if q.type=='MESH'][0]; o.data.transform(o.matrix_world); o.parent=None; o.matrix_world=Matrix()
for e in list(bpy.data.objects):
    if e is not o: bpy.data.objects.remove(e)
me=o.data; n=len(me.vertices); X=np.zeros(n*3); me.vertices.foreach_get('co',X); X=X.reshape(-1,3); [setattr(p,'use_smooth',True) for p in me.polygons]
_,first,un=np.unique(np.round(X,5),axis=0,return_index=True,return_inverse=True); un=un.ravel(); C=X[first]; m_=len(C); E=np.zeros(len(me.edges)*2,int); me.edges.foreach_get('vertices',E); E=un[E.reshape(-1,2)]; E=E[E[:,0]!=E[:,1]]
N=[b[0] for b in B]; J={k:i for i,k in enumerate(N)}; D=np.full((m_,len(N)),9e9)
for i,(k,par,a,b,r,q) in enumerate(B):
    a,b=np.array(a),np.array(b); t=np.clip(((C-a)@(b-a))/max((b-a)@(b-a),1e-9),0,1); d=np.linalg.norm(C-(a+t[:,None]*(b-a)),axis=1)/r; D[:,i]=np.where(q['m'](C),d,9e9) if 'm' in q else d
lab=D.argmin(1); fam=lambda k:k.rsplit('_',1)[0] if k[-2:] in('_1','_2','_3') and not k.startswith(('back','face')) else k
F={}; [F.setdefault(fam(k),[]).append(J[k]) for k in N]
for _ in range(3):                                       # a scrap of arm in the middle of somebody's back isn't arm
    for f,ix in F.items():
        g=np.nonzero(np.isin(lab,ix))[0]
        if not len(g) or f in('root','body','chest'): continue
        q=np.full(m_,-1); q[g]=np.arange(len(g)); e=E[(q[E[:,0]]>=0)&(q[E[:,1]]>=0)]; nc,cl=connected_components(coo_matrix((np.ones(len(e)),(q[e[:,0]],q[e[:,1]])),(len(g),)*2),False); sz=np.bincount(cl); bad=np.arange(nc)!=sz.argmax(); bad&=sz<max(400,.12*sz.max()); vb=g[bad[cl]]
        if len(vb): Z=D[vb].copy(); Z[:,ix]=9e9; lab[vb]=Z.argmin(1)
W=np.zeros((m_,len(N))); W[np.arange(m_),lab]=1; A=coo_matrix((np.ones(len(E)*2),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(m_,m_)).tocsr(); A.data[:]=1; A=diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
for _ in range(SMOOTH): W=.4*W+.6*(A@W)
nc,cl=connected_components(coo_matrix((np.ones(len(E)),(E[:,0],E[:,1])),(m_,m_)),False); sz=np.bincount(cl); big=sz[cl]>2000; T=cKDTree(C[big]); Wb=W[big]
for c in np.unique(cl[~big]): q=np.nonzero(cl==c)[0]; d,i=T.query(C[q]); W[q]=Wb[i[d.argmin()]]
W[W<.02]=0; ix=np.argsort(-W,axis=1)[:,:4]; K_=np.zeros_like(W); np.put_along_axis(K_,ix,np.take_along_axis(W,ix,1),1); W=(K_/np.maximum(K_.sum(1),1e-9)[:,None])[un]
S=bpy.context.scene; S.unit_settings.scale_length=.01; me.transform(Matrix.Scale(100,4)); ad=bpy.data.armatures.new('Rig'); ar=bpy.data.objects.new('Rig',ad); S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT')
for k,par,a,b,r,_q in B: e=ad.edit_bones.new(k); e.head=V(a)*100; e.tail=V(a)*100+V((0,0,5)); e.parent=ad.edit_bones[par] if par else None
bpy.ops.object.mode_set(mode='OBJECT'); [setattr(m,'name','body') for m in me.materials]
for k in N:
    g=o.vertex_groups.new(name=k); w=W[:,J[k]]
    for i in np.nonzero(w)[0]: g.add([int(i)],float(w[i]),'REPLACE')
o.parent=ar; o.modifiers.new('a','ARMATURE').object=ar; o.name='SKM_AH_L_'+name; os.makedirs('out',exist_ok=True); bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath('out/%s.blend'%name)); bpy.ops.object.select_all(action='SELECT'); bpy.context.view_layer.objects.active=ar
bpy.ops.export_scene.fbx(filepath='out/%s.fbx'%o.name,use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True); print('OK',name,n,len(me.polygons),{k:int((W[:,J[k]]>.5).sum()) for k in N})
if len(sys.argv)>2:
    import PIL.Image as I
    # about world axes: x forward/back, y sideways, z round
    P=dict(Omen=[{},dict(wing_l_1=(0,-48,20),wing_r_1=(0,48,-20),wing_l_2=(0,-25,15),wing_r_2=(0,25,-15),fan_l_1=(0,-22,10),fan_r_1=(0,22,-10),head=(12,0,25)),dict(wing_l_1=(0,30,-70),wing_r_1=(0,-30,70),wing_l_2=(0,10,-20),wing_r_2=(0,-10,20),fan_l_1=(0,18,-72),fan_r_1=(0,-18,72),leg_l_1=(-95,0,0),leg_r_1=(-95,0,0),leg_l_2=(120,0,0),leg_r_2=(120,0,0),chest=(20,0,0),head=(-20,0,20),arm_l_1=(-30,0,0),arm_r_1=(-30,0,0)),dict(leg_l_1=(-30,0,0),leg_l_2=(30,0,0),leg_r_1=(20,0,0),arm_l_1=(-50,0,0),arm_r_2=(-30,0,0),tail=(20,0,0))],
     Announcer=[{},dict(arm_l_1=(0,60,0),arm_r_1=(0,-60,0),arm_l_2=(-50,0,0),arm_r_2=(-50,0,0),leg_l_1=(-30,0,0),leg_l_2=(40,0,0),head=(35,0,0)),dict(arm_l_1=(0,-60,0),arm_r_1=(0,-30,30),arm_l_2=(0,-40,0),leg_l_1=(-70,-30,0),leg_r_1=(-60,30,0),leg_l_2=(100,0,0),leg_r_2=(90,0,0),neck=(-20,0,20),wire_l=(0,20,0),throat=(10,0,0)),dict(body=(40,0,0),chest=(20,0,0),arm_l_1=(-60,0,0),arm_r_1=(-60,0,0),neck=(-40,0,0),leg_r_1=(30,0,0),tie=(-50,0,0))],
     Zero=[{},dict(arm_l_1=(0,55,0),arm_r_1=(0,-55,0),arm_l_2=(-50,0,0),arm_r_2=(-50,0,0),low_l_1=(-40,0,0),low_r_1=(-40,0,0),low_l_2=(-40,0,0),leg_l_1=(-28,0,0),leg_l_2=(25,0,0),leg_r_1=(20,0,0),head=(15,0,-25),twin=(10,0,30)),dict(arm_l_1=(0,0,-75),arm_r_1=(0,0,75),low_l_1=(-60,0,-30),low_r_1=(-60,0,30),body=(12,0,0),jaw=(22,0,0),head=(-15,0,0)),dict(arm_l_1=(0,-55,0),arm_r_1=(0,50,0),low_l_1=(0,30,0),chest=(0,0,25),leg_r_1=(-60,0,0),leg_r_2=(70,0,0),robe=(20,0,0),jaw=(-15,0,0))],
     Behind=[{},dict(leg_1_1=(-25,0,0),leg_1_2=(35,0,0),leg_4_1=(0,-30,0),leg_4_2=(0,35,0),leg_5_1=(0,-30,0),leg_5_2=(0,30,0),leg_8_1=(20,0,0),back_1=(0,-25,0),back_3=(20,20,0),back_5=(-20,25,0)),dict(leg_1_1=(-60,0,20),leg_1_2=(-20,0,0),leg_2_1=(-60,0,-20),leg_2_2=(-20,0,0),body=(-14,0,0),face_1=(-10,0,-15),face_3=(0,0,20)),dict(leg_3_1=(0,0,25),leg_4_1=(0,0,25),leg_5_1=(0,0,-20),leg_6_1=(0,0,-20),leg_7_2=(30,0,0),back_2=(30,0,0),back_4=(-30,0,0),back_6=(0,30,0))])[name]
    S.render.engine='CYCLES'; S.cycles.samples=8; S.cycles.use_denoising=True; S.render.resolution_x=S.render.resolution_y=560; S.view_settings.view_transform='Standard'; w=bpy.data.worlds.new('w'); S.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.6,.6,.62,1); l=bpy.data.lights.new('l','SUN'); l.energy=2.2; q=bpy.data.objects.new('l',l); q.rotation_euler=(.8,.3,.5); S.collection.objects.link(q)
    k=bpy.data.objects.new('c',bpy.data.cameras.new('c')); S.collection.objects.link(k); S.camera=k; k.data.type='ORTHO'; R=dict(Omen=300,Announcer=400,Zero=360,Behind=740)[name]; k.data.ortho_scale=R; k.data.clip_end=5000; out=[]
    for p in P:
        for b in ar.pose.bones: b.matrix_basis=Matrix()
        bpy.context.view_layer.update()
        for q in N:
            if q in p: b=ar.pose.bones[q]; x,y,z=[math.radians(t) for t in p[q]]; r=(Matrix.Rotation(z,4,'Z')@Matrix.Rotation(y,4,'Y')@Matrix.Rotation(x,4,'X')); m=b.matrix.copy(); c=Matrix.Translation(m.to_translation()); b.matrix=c@r@c.inverted()@m; bpy.context.view_layer.update()
        for az in (20,115): d=V((math.sin(math.radians(az)),-math.cos(math.radians(az)),.2)).normalized(); k.location=V((0,40 if name=='Behind' else 0,dict(Omen=125,Announcer=175,Zero=150,Behind=130)[name]))+d*1500; k.rotation_euler=(-d).to_track_quat('-Z','Y').to_euler(); S.render.filepath='/tmp/q_%s.png'%name; bpy.ops.render.render(write_still=True); out.append(I.open('/tmp/q_%s.png'%name).convert('RGB').resize((480,480)))
    im=I.new('RGB',(1920,960)); [im.paste(q,(i%4*480,i//4*480)) for i,q in enumerate(out)]; im.save('/tmp/any_%s.jpg'%name,quality=88)
