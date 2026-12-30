"""fit.py <name> [render]  a Meshy person -> the game's skeleton (the same bones as the MetaHumans, so the same animations), in the pose they were made in"""
import bpy,bmesh,sys,json,math,os
from mathutils import Vector,Matrix,Quaternion
from mathutils.bvhtree import BVHTree
import numpy as np
name=sys.argv[1]; J=json.load(open('joints.json'))[name]; V=Vector; KEEP=['pelvis','spine_01','spine_02','spine_03','spine_04','spine_05','neck_01','neck_02','head']+[b+s for s in('_l','_r') for b in('clavicle','upperarm','lowerarm','hand','thigh','calf','foot','ball')]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath='/home/claude/limbs/limbs_Husk_body.fbx'); A=next(o for o in bpy.data.objects if o.type=='ARMATURE'); W=A.matrix_world.copy()
for o in list(bpy.data.objects):
    if o.type=='MESH': bpy.data.objects.remove(o)
bpy.ops.import_scene.gltf(filepath='light/'+name+'.glb'); M=[o for o in bpy.context.scene.objects if o.type=='MESH']; ob=M[0]; mw=ob.matrix_world.copy(); ob.parent=None; ob.data.transform(mw); ob.matrix_world=Matrix()
for o in list(bpy.data.objects):
    if o not in(A,ob) and o.type=='EMPTY' : bpy.data.objects.remove(o)
S=J.get('scale',1.); ob.data.transform(Matrix.Scale(S,4)); bm=bmesh.new(); bm.from_mesh(ob.data); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=1e-5) if J.get('weld',True) else None; bm.to_mesh(ob.data); T=BVHTree.FromBMesh(bm); bm.free()
def mid(p,ax=1):
    p=V(p)*S; d=V((0,0,0)); d[ax]=1; o=p.copy(); o[ax]=-5; H=[]
    while True:
        h=T.ray_cast(o,d,10)
        if h[0] is None: break
        H.append(h[0][ax]); o=h[0]+d*1e-4
    if len(H)<2: return p
    I=[(a,b) for a,b in zip(H,H[1:]) if b-a>.012 and T.ray_cast(V([ (a+b)/2 if k==ax else p[k] for k in range(3)]),d,5)[0]]
    c=[(a+b)/2 for a,b in I if a-.02<=p[ax]<=b+.02]; p[ax]=c[0]*.7+p[ax]*.3 if c else p[ax]; return p
P={}
for k,v in J['at'].items(): P[k]=mid(v) if k.split('_')[0] in('upperarm','lowerarm','hand','calf','foot') and not J.get('exact') else V(v)*S
bones=A.data.bones; at0={b.name:W@b.head_local for b in bones}
# spine: spread like the original between the pelvis and the neck, through a middle point
a0,n0=at0['pelvis'],at0['neck_01']; m=P.pop('chest',None)
for k in('spine_01','spine_02','spine_03','spine_04','spine_05'):
    t=(at0[k].z-a0.z)/(n0.z-a0.z); a,b=P['pelvis'],P['neck_01']; q=a.lerp(b,t)
    if m: c=2*V(m)-(a+b)/2; q=(1-t)**2*a+2*t*(1-t)*c+t*t*b
    P[k]=q
end={'head':P.pop('top'),'hand_l':P.pop('tip_l'),'hand_r':P.pop('tip_r'),'ball_l':P['ball_l']+V((0,-.06,0)),'ball_r':P['ball_r']+V((0,-.06,0))}
nxt={'pelvis':'spine_01','spine_01':'spine_02','spine_02':'spine_03','spine_03':'spine_04','spine_04':'spine_05','spine_05':'neck_01','neck_01':'neck_02','neck_02':'head'}
for s in('_l','_r'): nxt.update({'clavicle'+s:'upperarm'+s,'upperarm'+s:'lowerarm'+s,'lowerarm'+s:'hand'+s,'thigh'+s:'calf'+s,'calf'+s:'foot'+s,'foot'+s:'ball'+s})
e0={'head':at0['head']+V((0,0,.2)),'hand_l':at0['middle_02_l'],'hand_r':at0['middle_02_r'],'ball_l':at0['ball_l']+V((0,-.06,0)),'ball_r':at0['ball_r']+V((0,-.06,0))}
new={}; mh={k:(W@bones[k].matrix_local).to_3x3().normalized() for k in KEEP}
for k in KEEP:
    d0=((at0[nxt[k]] if k in nxt else e0[k])-at0[k]).normalized(); d1=((P[nxt[k]] if k in nxt else end[k])-P[k]).normalized(); R=d0.rotation_difference(d1).to_matrix() if k!='pelvis' else Matrix.Identity(3)
    if k.startswith('ball'): R=Matrix.Identity(3)
    new[k]=Matrix.Translation(P[k])@(R@(W@bones[k].matrix_local).to_3x3().normalized()).to_4x4()
bpy.context.view_layer.objects.active=A; bpy.ops.object.mode_set(mode='EDIT'); E=A.data.edit_bones; Wi=W.inverted()
par={k:E[k].parent.name if E[k].parent else None for k in KEEP}
for b in list(E):
    if b.name not in KEEP: E.remove(b)
for k in KEEP: b=E[k]; b.use_connect=False
for k in KEEP:
    b=E[k]; L=.08/S*0+ .08; mm=Wi@new[k]; mm=Matrix.Translation(mm.to_translation())@mm.to_3x3().normalized().to_4x4(); b.length=8; b.matrix=mm
bpy.ops.object.mode_set(mode='OBJECT')
# ---- weights: heat, worked out on a closed copy, with the bones as they run (not as they point)
hb=bpy.data.armatures.new('H'); ho=bpy.data.objects.new('H',hb); bpy.context.collection.objects.link(ho); bpy.context.view_layer.objects.active=ho; bpy.ops.object.mode_set(mode='EDIT')
for k in KEEP:
    b=hb.edit_bones.new(k); b.head=P[k]; q=P[nxt[k]] if k in nxt else end[k]; b.tail=q if (q-P[k]).length>.01 else P[k]+V((0,0,.02))
    if k.startswith('clavicle'): b.head=P[k].lerp(P['upperarm'+k[-2:]],.35)
bpy.ops.object.mode_set(mode='OBJECT')
import scipy.sparse as sp, scipy.sparse.linalg as sl
from scipy.sparse.csgraph import connected_components
X=np.array([v.co[:] for v in ob.data.vertices]); _,first,un=np.unique(np.round(X,5),axis=0,return_index=True,return_inverse=True); un=un.ravel(); co=X[first]; n=len(co); KI={k:i for i,k in enumerate(KEEP)}
ed=np.empty(len(ob.data.edges)*2,int); ob.data.edges.foreach_get('vertices',ed); ed=un[ed.reshape(-1,2)]; ed=ed[ed[:,0]!=ed[:,1]]
RAD=dict(pelvis=.16,spine=.15,neck=.075,head=.12,clavicle=.085,upperarm=.066,lowerarm=.056,hand=.050,thigh=.095,calf=.080,foot=.055,ball=.050); RAD.update(J.get('rad',{}))
D=[]
for k in KEEP:
    b=hb.bones[k]; a,b=np.array(b.head_local[:]),np.array(b.tail_local[:]); t=np.clip(((co-a)@(b-a))/((b-a)@(b-a)),0,1); D.append(np.linalg.norm(co-(a+t[:,None]*(b-a)),axis=1)/(RAD.get(k) or RAD[k.split('_')[0]])/S)
D=np.array(D).T; lab=D.argmin(1); REG=dict(arm_l=[KI[b+'_l'] for b in('upperarm','lowerarm','hand')],arm_r=[KI[b+'_r'] for b in('upperarm','lowerarm','hand')],leg_l=[KI[b+'_l'] for b in('thigh','calf','foot','ball')],leg_r=[KI[b+'_r'] for b in('thigh','calf','foot','ball')],trunk=[KI[k] for k in KEEP if k.split('_')[0] in('pelvis','spine','neck','head','clavicle')])
for rnd_ in range(3):                                  # an island of arm in the middle of the trousers isn't arm
    for r,ix in REG.items():
        m=np.isin(lab,ix)
        if not m.any(): continue
        id_=np.nonzero(m)[0]; q=np.full(n,-1); q[id_]=np.arange(len(id_)); e=ed[m[ed[:,0]]&m[ed[:,1]]]; nc,cl=connected_components(sp.coo_matrix((np.ones(len(e)),(q[e[:,0]],q[e[:,1]])),(len(id_),len(id_))),False); size=np.bincount(cl)
        near=np.minimum.reduceat(D[id_][:,ix].min(1)[np.argsort(cl,kind='stable')],np.r_[0,np.cumsum(size)[:-1]])
        bad=near>J.get('core',.78); vb=id_[bad[cl]]
        if len(vb): Z=D[vb].copy(); Z[:,ix]=9e9; alt=Z.argmin(1); ok=Z.min(1)<9e8; lab[vb[ok]]=alt[ok]
exec(J.get('fix',''))
# skin that was only stuck together because the arm hung against it: cut it
AR=np.full(n,0); [AR.__setitem__(np.isin(lab,REG[r]),i) for r,i in(('arm_l',1),('arm_r',2),('leg_l',3),('leg_r',4))]
zsh=min(P['upperarm_l'].z,P['upperarm_r'].z)-J.get('armpit',.13)*S; zc=P['thigh_l'].z-J.get('crotch',.14)*S
def web(a,b,z): a_,b_=np.minimum(a,b),np.maximum(a,b); return ((a_!=b_)&((((a_==1)|(a_==2)|(b_==1)|(b_==2))&(z<np.where((b_==2)|(a_==2),P['upperarm_r'].z,P['upperarm_l'].z)-J.get('armpit',.13)*S))|((a_==3)&(b_==4)&(z<zc))))
ke=~web(AR[ed[:,0]],AR[ed[:,1]],np.minimum(co[ed[:,0],2],co[ed[:,1],2])); CUT=[p.index for p in ob.data.polygons if any(web(AR[un[a]],AR[un[b]],min(X[a,2],X[b,2])) for a,b in zip(p.vertices,list(p.vertices[1:])+[p.vertices[0]]))]; print(name,'cut',len(CUT),'of',len(ob.data.polygons)); ed=ed[ke]
w=np.zeros((n,len(KEEP))); w[np.arange(n),lab]=1
L_=np.linalg.norm(co[ed[:,0]]-co[ed[:,1]],axis=1); ew=np.clip(.012*S/np.maximum(L_,1e-4),.2,4)
G=sp.coo_matrix((np.r_[ew,ew],(np.r_[ed[:,0],ed[:,1]],np.r_[ed[:,1],ed[:,0]])),(n,n)).tocsr(); dg=np.asarray(G.sum(1)).ravel(); h=np.full(n,J.get('heat',.075))
w=sl.splu((sp.diags(dg+h)-G).tocsc()).solve(h[:,None]*w); w=np.maximum(w,0)
nc,cl=connected_components(sp.coo_matrix((np.ones(len(ed)),(ed[:,0],ed[:,1])),(n,n)),False); size=np.bincount(cl); small=size[cl]<J.get('scrap',160)          # hair, shells, buttons: go with whatever they're stuck on, in one piece
if small.any():
    from scipy.spatial import cKDTree
    tr=cKDTree(co[~small]); bw=w[~small]
    for c in np.unique(cl[small]): m=np.nonzero(cl==c)[0]; d,i=tr.query(co[m]); w[m]=bw[i[d.argmin()]]
O=w[un]; print(name,n,{k:int((lab==i).sum()) for k,i in KI.items() if k.split('_')[0] in('hand','upperarm','thigh','head')})
for f in J.get('rigid',[]): exec(f)
top=np.argsort(-O,1)[:,4:]; np.put_along_axis(O,top,0,1); O[O<.01]=0; O/=np.maximum(O.sum(1,keepdims=True),1e-9)
bpy.data.objects.remove(ho)
for g in list(ob.vertex_groups): ob.vertex_groups.remove(g)
VG=[ob.vertex_groups.new(name=k) for k in KEEP]
for vi,row in enumerate(O):
    for bi in np.nonzero(row)[0]: VG[bi].add([vi],float(row[bi]),'REPLACE')
A.animation_data_clear(); A.rotation_mode='XYZ'; A.scale=(.01,.01,.01); A.location=(0,0,0); A.rotation_euler=(0,0,0)
if CUT:
    bm=bmesh.new(); bm.from_mesh(ob.data); AL=bm.verts.layers.int.new('ar'); bm.verts.ensure_lookup_table(); bm.verts.index_update(); bm.faces.ensure_lookup_table(); uvl=bm.loops.layers.uv.active; mark={v for i in CUT for v in bm.faces[i].verts}
    for v in bm.verts: v[AL]=int(AR[un[v.index]])
    bmesh.ops.delete(bm,geom=[bm.faces[i] for i in CUT],context='FACES_ONLY'); bmesh.ops.delete(bm,geom=[e for e in bm.edges if not e.link_faces],context='EDGES'); bmesh.ops.delete(bm,geom=[v for v in bm.verts if not v.link_edges],context='VERTS'); nf=0; made=set()
    im_=next(n_.image for n_ in ob.data.materials[0].node_tree.nodes if n_.type=='TEX_IMAGE' and any(l.to_socket.name=='Base Color' for o_ in n_.outputs for l in o_.links)) if any(n_.type=='TEX_IMAGE' for n_ in ob.data.materials[0].node_tree.nodes) else None
    if im_: IW,IH=im_.size; IP=np.empty(IW*IH*4,np.float32); im_.pixels.foreach_get(IP); IP=IP.reshape(IH,IW,4)
    px=lambda u:IP[int(u[1]%1*(IH-1)),int(u[0]%1*(IW-1)),:3] if im_ else np.zeros(3)
    def safe(u):                                 # the darkest it gets close by: a corner on the edge of its patch has black next to it
        if not im_: return 1.
        x,y=int(u[0]%1*(IW-1)),int(u[1]%1*(IH-1)); r=max(3,IW//340); return float(IP[max(0,y-r):y+r+1,max(0,x-r):x+r+1,:3].mean(2).min())
    # What was hidden isn't there: hang a panel just inside the edges, front to back, all the way down. Seen only when the arm lifts, so one bit of its own cloth all over will do
    DV=bm.verts.layers.deform.active; edge=[v for v in bm.verts if v in mark and any(e.is_boundary for e in v.link_edges)]
    def panel(vs,toward):
        global nf
        if len(vs)<8: return
        z0,z1=min(v.co.z for v in vs),max(v.co.z for v in vs); st=.012*S; R_=[]
        for z in np.arange(z0+st/2,z1,st):
            r=[v for v in vs if abs(v.co.z-z)<st*1.3]
            if len(r)<2: R_.append(None); continue
            a,b=min(r,key=lambda v:v.co.y),max(r,key=lambda v:v.co.y); R_.append((z,a,b) if b.co.y-a.co.y>.008*S else None)
        R_=[q for q in R_ if q]
        if len(R_)<3: return
        def sm(x): x=np.array(x,float); return np.array([np.median(x[max(0,i-2):i+3]) for i in range(len(x))])
        ay,by,ax,bx=[sm(q) for q in ([a.co.y for _,a,b in R_],[b.co.y for _,a,b in R_],[a.co.x for _,a,b in R_],[b.co.x for _,a,b in R_])]
        near=[l for v in vs for l in v.link_loops]; k_=[px(l[uvl].uv) for l in near]; ok_=[i for i,c_ in enumerate(k_) if safe(near[i][uvl].uv)>J.get('cloth',0)]; near=[near[i] for i in ok_]; k_=[k_[i] for i in ok_]
        if not near and J.get('cloth',0): near=[l for v in bm.verts if z0<v.co.z<z1 and v[AL]==0 for l in v.link_loops if safe(l[uvl].uv)>J['cloth']]; k_=[px(l[uvl].uv) for l in near]
        if not near: near=[l for v in vs for l in v.link_loops]; k_=[px(l[uvl].uv) for l in near]
        a_=np.median(np.array(k_),0); u=near[int(np.argmin([np.abs(q-a_).sum() for q in k_]))][uvl].uv.copy(); N=8; rows=[]
        for k,(z,a,b) in enumerate(R_):
            w_=by[k]-ay[k]; row=[]
            for i in range(N+1):
                t=-.06+1.12*i/N; v=bm.verts.new((ax[k]+(bx[k]-ax[k])*t+toward*(.14*w_*math.sin(math.pi*min(max(t,0),1))-.004*S),ay[k]+w_*t,z)); t=min(max(t,0),1); m={}
                for src,q in((a,1-t),(b,t)):
                    for g,x in src[DV].items(): m[g]=m.get(g,0)+x*q
                for g,x in m.items(): v[DV][g]=x
                row.append(v)
            rows.append((z,row))
        for (za,p_),(zb,q_) in zip(rows,rows[1:]):
            if zb-za>.05*S: continue
            for i in range(N):
                f=bm.faces.new((p_[i],p_[i+1],q_[i+1],q_[i]) if toward>0 else (q_[i],q_[i+1],p_[i+1],p_[i])); f.smooth=True; f.material_index=0; nf+=1
                for l in f.loops: l[uvl].uv=u+Vector((.014*(l.vert.co.y-ay.mean())/S,.014*(l.vert.co.z-(z0+z1)/2)/S)) if J.get('cloth',0) else u+Vector((.0008*math.sin(l.vert.co.y*90),.0008*math.sin(l.vert.co.z*70)))
    AG=set(KI[k+s] for s in('_l','_r') for k in('upperarm','lowerarm','hand')); LG=set(KI[k+s] for s in('_l','_r') for k in('lowerarm','hand')); aw=lambda v,G_=AG:sum(x for g,x in v[DV].items() if g in G_)
    edge=[v for v in edge if (aw(v)>.45 if v[AL] in(1,2) else aw(v,LG)<.10)]
    for s_,sg in((1,1),(2,-1)):
        mine=[v for v in edge if v[AL]==s_]
        if not mine: continue
        zt=max(v.co.z for v in mine)+.02*S; panel(mine,-sg); panel([v for v in edge if v[AL] not in(1,2) and (v.co.x-P['pelvis'].x)*sg>.04*S and v.co.z<zt],sg)
    if any(v[AL]==3 for v in edge) and any(v[AL]==4 for v in edge): panel([v for v in edge if v[AL]==3 and abs(v.co.x-P['pelvis'].x)<.07*S],-1); panel([v for v in edge if v[AL]==4 and abs(v.co.x-P['pelvis'].x)<.07*S],1)
    if J.get('cloth',0):                          # scraps of the clothes that came out black when the skin was baked again
        ok=[l for v in bm.verts if v.co.z<P['pelvis'].z+.1*S and v.co.z>P['pelvis'].z-.25*S for l in v.link_loops if safe(l[uvl].uv)>J['cloth']]; q0=ok[len(ok)//2][uvl].uv.copy(); nb=0
        for f in bm.faces:
            c=f.calc_center_median(); uc=sum((l[uvl].uv for l in f.loops),Vector((0,0)))/len(f.loops)
            if c.z<P['spine_03'].z+.05*S and px(uc).mean()<.10 and max(px(l[uvl].uv).mean() for l in f.loops)<.45 and not any(v[DV].get(KI['head'],0)>.2 for v in f.verts):
                nb+=1
                for l in f.loops: l[uvl].uv=q0+Vector((.014*(l.vert.co.y-c.y+l.vert.co.x-c.x)/S,.014*(l.vert.co.z-c.z)/S))
        print(name,'black scraps',nb)
    bm.normal_update(); bm.verts.layers.int.remove(AL); bm.to_mesh(ob.data); bm.free(); print(name,'patched',nf)
ob.data.transform(Wi); ob.parent=A; ob.matrix_parent_inverse=Matrix(); ob.matrix_basis=Matrix(); md=ob.modifiers.new('A','ARMATURE'); md.object=A; ob.name='SKM_AH_L_'+name.replace('-','_'); ob.data.name=ob.name
if J.get('stand',True):
    # Unreal plays a clip as the change from the husk's resting pose to ours, so arms and legs have to rest the way a husk's do. The back and the neck stay as they were made: that's who they are
    LIMB=[b+s for s in('_l','_r') for b in('clavicle','upperarm','lowerarm','hand','thigh','calf','foot','ball')]; G_={}
    for k in KEEP:
        o=(Wi@new[k]); o=Matrix.Translation(o.to_translation())@o.to_3x3().normalized().to_4x4(); q=par[k] if par[k] in KEEP else None
        if q is None: G_[k]=o; continue
        oq=Wi@new[q]; oq=Matrix.Translation(oq.to_translation())@oq.to_3x3().normalized().to_4x4(); L0=oq.inverted()@o
        R0=mh[q].inverted()@mh[k] if k in LIMB else L0.to_3x3()
        G_[k]=G_[q]@(Matrix.Translation(L0.to_translation())@R0.to_4x4())
    bpy.context.view_layer.objects.active=A
    for k in KEEP: A.pose.bones[k].matrix=G_[k]; bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active=ob; bpy.ops.object.modifier_apply(modifier='A')
    bpy.context.view_layer.objects.active=A; bpy.ops.object.mode_set(mode='POSE'); bpy.ops.pose.armature_apply(selected=False); bpy.ops.object.mode_set(mode='OBJECT'); md=ob.modifiers.new('A','ARMATURE'); md.object=A
    # and on the floor
    z=min(v.co.z for v in ob.data.vertices); print(name,'lowest',round(z,1),'cm')
for i,m in enumerate(ob.data.materials): m.name='body'
os.makedirs('out',exist_ok=True); bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath('out/'+name+'.blend'))
bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); A.select_set(True); bpy.context.view_layer.objects.active=A
for e in bpy.data.objects: e.select_set(e in(A,ob))
bpy.ops.export_scene.fbx(filepath='out/'+ob.name+'.fbx',use_selection=True,object_types={'ARMATURE','MESH','EMPTY'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',colors_type='LINEAR',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False)
print('ok',name,len(X),[(k,[round(c,2) for c in P[k]]) for k in('upperarm_l','lowerarm_l','hand_l','calf_l','foot_l')])
