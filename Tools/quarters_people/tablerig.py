"""The Table: eight people who sat down to dinner. Its own rig: ten arms with an elbow each, eight heads on their necks, and a body in two halves that can come apart.
   tablerig.py  -> out/SKM_AH_Q_Table_L.fbx, _R.fbx (same bones), out/table.blend. Reads out/table0.blend (tab0.py: the model, thinned out). +X is its left"""
import bpy,bmesh,numpy as np,sys,math
from mathutils import Vector as V,Matrix,noise
from scipy.sparse import coo_matrix,diags
bpy.ops.wm.open_mainfile(filepath='out/table0.blend'); o=[q for q in bpy.data.objects if q.type=='MESH'][0]
# ---- the chair skids their hands have grown into would stretch: they stop short
CUT=[((1.52,1.62),(-.12,.06),.12),((1.40,1.50),(-.80,-.60),.17),((1.38,1.48),(.95,1.5),.12)]
b=bmesh.new(); b.from_mesh(o.data); b.verts.ensure_lookup_table()
kill=[f for f in b.faces if any(x[0]<abs(c.x)<x[1] and y[0]<c.y<y[1] and c.z<z for c in [f.calc_center_median()] for x,y,z in CUT)]; print('cut',len(kill)); bmesh.ops.delete(b,geom=kill,context='FACES'); b.to_mesh(o.data); b.free(); me=o.data
n=len(me.vertices); X=np.zeros(n*3); me.vertices.foreach_get('co',X); X=X.reshape(-1,3); E=np.zeros(len(me.edges)*2,int); me.edges.foreach_get('vertices',E); E=E.reshape(-1,2)
# ---- where its joints are (its left; the other side's the same)
ARM=[((1.30,-.80,.90),(1.51,-1.09,.56),(1.51,-1.15,.15),(1.66,-1.50,.02)),((1.50,-.33,.93),(1.75,-.48,.56),(1.74,-.49,.17),(2.04,-.51,.02)),((1.55,-.02,.98),(1.90,-.01,.57),(1.93,0,.17),(2.26,.02,.02)),((1.45,.60,1.04),(1.73,.69,.55),(1.73,.68,.17),(2.02,.55,.02)),((1.40,1.05,.95),(1.63,1.20,.55),(1.66,1.24,.17),(1.86,1.52,.02))]
SPARE=((1.73,-.56,.45),(1.70,-.67,.17),(1.88,-.88,.03)); LOOP=((1.32,.24,.92),(1.62,.30,.50),(1.73,.36,.15))
HEAD=[('A',-.58,-.25,.98,.74,(-.58,-.34,.52)),('B',-.20,-.24,.98,.72,(-.20,-.32,.47)),('C',.25,-.25,.98,.70,(.25,-.34,.46)),('D',.59,-.25,.98,.70,(.60,-.33,.48)),('E',-.41,.03,1.10,1.0,(-.41,-.03,.80)),('F',-.15,.03,1.08,.97,(-.15,.0,.78)),('G',.16,.02,1.08,.97,(.15,.0,.77)),('H',.44,.02,1.10,1.0,(.44,-.02,.79))]
B={'root':((0,0,1.0),None),'body_l':((.55,.1,1.05),'root'),'body_r':((-.55,.1,1.05),'root')}
for s,side in ((1,'l'),(-1,'r')):
    m=lambda p: (p[0]*s,p[1],p[2])
    for i,(S,K,W,H) in enumerate(ARM):
        k='leg_%02d_'%(i+1+(0 if s>0 else 5)); B[k+'1']=(m(S),'body_'+side); B[k+'2']=(m(K),k+'1'); B[k+'3']=(m(W),k+'2')
    B['loop_'+side]=(m(LOOP[0]),'body_'+side)
for q,x,y,z,z1,c in HEAD: side='l' if x>0 else 'r'; B['neck_'+q]=((x,y,z),'body_'+side); B['head_'+q]=((x,y*.9+c[1]*.1,z1),'neck_'+q)
N=list(B); J={k:i for i,k in enumerate(N)}; W=np.zeros((n,len(N)))
sm=lambda a,b,x: (lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
def seg(P,a,c):
    a,c=np.array(a),np.array(c); d=c-a; t=np.clip(((P-a)@d)/(d@d),0,1); return np.linalg.norm(P-a-t[:,None]*d,axis=1),t
W[:,J['body_l']]=sm(-.32,.32,X[:,0]); W[:,J['body_r']]=1-W[:,J['body_l']]
def lay(D,m):                                                                # D: bone -> share, over what's there by m
    global W
    W*=(1-m)[:,None]
    for k,v in D.items(): W[:,J[k]]+=m*v
for s in (1,-1):
    P=X*np.array((s,1,1)); side='l' if s>0 else 'r'
    d0,t0=seg(P,LOOP[0],LOOP[1]); d1,t1=seg(P,LOOP[1],LOOP[2]); lay({'loop_'+side:1.},np.maximum(sm(.17,.12,d0)*sm(.12,.45,t0),sm(.17,.13,d1)*(P[:,2]<.55)))
    legs=[]
    for i,(S,K,Wr,H) in enumerate(ARM):
        a,ta=seg(P,S,K); f,tf=seg(P,K,Wr); h,th=seg(P,Wr,H); legs.append((np.minimum(np.minimum(a-.02,f),h-.10),a,ta,f,tf,h,th))
    best=np.argmin([l[0] for l in legs],axis=0); sp0,_=seg(P,SPARE[0],SPARE[1]); sp1,_=seg(P,SPARE[1],SPARE[2]); spare=np.minimum(sp0,sp1-.10)
    for i,(S,K,Wr,H) in enumerate(ARM):
        dm,a,ta,f,tf,h,th=legs[i]; k='leg_%02d_'%(i+1+(0 if s>0 else 5)); S,K,Wr=map(np.array,(S,K,Wr)); u=(K-S)/np.linalg.norm(K-S); al=(P-S)@u; out=np.array((u[0],u[1],0)); out/=np.linalg.norm(out); ao=(P-S)@out
        m=sm(.19,.12,dm)*np.maximum(sm(-.10,.13,al),sm(.05,.2,ao)*(P[:,2]<.8)); m*=(best==i)|(dm<.05)
        low=(P[:,2]<.45); m=np.where((f<.13)|((h<.24)&(P[:,2]<.22)),np.maximum(m,(best==i)*1.),m)
        v=(Wr-K)/np.linalg.norm(Wr-K); ak=(P-K)@((u+v)/np.linalg.norm(u+v)); two=sm(-.07,.07,ak); aw=(P-Wr)@v; three=sm(-.05,.05,aw)*(two>.5)
        lay({k+'1':1-two,k+'2':two*(1-three),k+'3':two*three},m)
        if i==1: g=(spare<.12)&(spare<dm-.0)&(P[:,2]<.5); lay({k+'2':1.},g*1.)
for q,x,y,z,z1,c in HEAD:
    d,t=seg(X,(x,y,z),(x,y*.9+c[1]*.1,z1)); r=np.linalg.norm((X-np.array(c))/np.array((.20,.27,.26)),axis=1); others=np.min([np.linalg.norm((X-np.array(h[5]))/np.array((.20,.27,.26)),axis=1) for h in HEAD if h[0]!=q],axis=0)
    hm=sm(1.25,1.0,r)*(r<others)*(X[:,2]<z1+.12); nm=sm(.14,.08,d)*sm(z+.06,z-.08,X[:,2]); hs=sm(z1+.06,z1-.06,X[:,2]); lay({'neck_'+q:1-hs,'head_'+q:hs},np.maximum(hm,nm))
# ---- even it out along the skin
A=coo_matrix((np.ones(len(E)*2),(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),shape=(n,n)).tocsr(); A=diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A
for _ in range(9): W=.45*W+.55*(A@W)
W[W<.02]=0; ix=np.argsort(-W,axis=1)[:,:4]; K_=np.zeros_like(W); np.put_along_axis(K_,ix,np.take_along_axis(W,ix,1),1); W=K_/K_.sum(1)[:,None]
# ---- which half: by the bones it follows, else by where it is, and the edge isn't straight
side=np.array([1 if k.endswith('_l') or k in ('neck_C','neck_D','neck_G','neck_H','head_C','head_D','head_G','head_H') or (k.startswith('leg') and int(k[4:6])<6) else -1 if k!='root' else 0 for k in N])
own=np.array([0 if k.startswith('body') or k=='root' else 1 for k in N]); lean=(W*own*side).sum(1)
edge=np.array([noise.noise(V((0,p[1]*5,p[2]*5)))*.10+noise.noise(V((3,p[1]*19,p[2]*19)))*.035 for p in X]); half=np.where(abs(lean)>.3,np.sign(lean),np.sign(X[:,0]-edge))
torn=np.clip(1-abs(X[:,0]-edge)/.20,0,1)*(abs(lean)<.5)
np.savez('/tmp/tablew.npz',X=X,W=W,half=half,torn=torn)
c=me.color_attributes.new('Col','FLOAT_COLOR','POINT'); c.data.foreach_set('color',np.c_[torn,np.zeros((n,2)),np.ones(n)].ravel())
ad=bpy.data.armatures.new('Rig'); ar=bpy.data.objects.new('Rig',ad); S=bpy.context.scene; S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT')
for k,(p,q) in B.items(): e=ad.edit_bones.new(k); e.head=p; e.tail=V(p)+V((0,0,.04)); e.parent=ad.edit_bones[q] if q else None
bpy.ops.object.mode_set(mode='OBJECT'); me.materials.clear(); me.materials.append(bpy.data.materials.get('T') or bpy.data.materials.new('table')); me.polygons.foreach_set('use_smooth',[True]*len(me.polygons))
for k in N: 
    g=o.vertex_groups.new(name=k); w=W[:,J[k]]
    for i in np.nonzero(w)[0]: g.add([int(i)],float(w[i]),'REPLACE')
nv=np.zeros(n*3); me.vertices.foreach_get('normal',nv); nv=nv.reshape(-1,3)
o.parent=ar; o.modifiers.new('a','ARMATURE').object=ar; o.name='SKM_AH_Q_Table'; bpy.ops.wm.save_as_mainfile(filepath='out/table.blend')
# Unreal wants centimetres: in metres the root bone comes in a hundred times too big, and everything on it goes to nothing
S.unit_settings.scale_length=.01; me.transform(Matrix.Scale(100,4)); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT'); [(setattr(e,'head',e.head*100),setattr(e,'tail',e.head+V((0,0,4)))) for e in ad.edit_bones]; bpy.ops.object.mode_set(mode='OBJECT')
for name,s in (('L',1),('R',-1)):
    q=o.copy(); q.data=me.copy(); S.collection.objects.link(q); q.name='SKM_AH_Q_Table_'+name; b=bmesh.new(); b.from_mesh(q.data); hs=half
    bmesh.ops.delete(b,geom=[f for f in b.faces if sum(hs[v.index] for v in f.verts)*s<0],context='FACES'); bmesh.ops.delete(b,geom=[v for v in b.verts if not v.link_faces],context='VERTS'); b.to_mesh(q.data); b.free(); q.data.normals_split_custom_set_from_vertices([nv[i].tolist() for i in [min(range(1),default=0)]*0] or [tuple(v.normal) for v in q.data.vertices])
    bpy.ops.object.select_all(action='DESELECT'); q.select_set(True); ar.select_set(True); bpy.context.view_layer.objects.active=ar
    bpy.ops.export_scene.fbx(filepath='out/%s.fbx'%q.name,use_selection=True,object_types={'ARMATURE','MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',colors_type='LINEAR',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False,apply_unit_scale=True); print(q.name,len(q.data.polygons))
