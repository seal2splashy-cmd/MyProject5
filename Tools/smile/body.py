"""stage 1: weld, skeleton, weights -> /tmp/v1.blend (metres, facing -Y)"""
import bpy,bmesh,math,collections; from mathutils import Vector,Matrix; from mathutils.bvhtree import BVHTree; from mathutils.kdtree import KDTree
bpy.ops.wm.open_mainfile(filepath='/tmp/bunny2.blend'); S=bpy.context.scene
clamp=lambda x,a=0.,b=1.:min(max(x,a),b); smooth=lambda a,b,x:(lambda t:t*t*(3-2*t))(clamp((x-a)/(b-a)))
for o in list(S.objects):
    if o.type=='MESH': W=o.matrix_world.copy(); o.data=o.data.copy(); o.parent=None; o.data.transform(W); o.matrix_world=Matrix()
for o in list(S.objects):
    if o.type!='MESH': bpy.data.objects.remove(o)
B=S.objects['B_Tailored Suit - A Pose']; me=B.data; me.normals_split_custom_set([(0,0,0)]*len(me.loops)) if me.has_custom_normals else None
bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=1e-6); bmesh.ops.triangulate(bm,faces=[f for f in bm.faces if len(f.verts)>3])
# spikes left by the generator on the sleeves: take each one down to its neighbours, leave the folds
bm.verts.ensure_lookup_table(); fix=0
for it in range(14):
    N={}
    for v in bm.verts:
        ax=abs(v.co.x)
        if not (ax>.155 and v.co.z>.985 and v.co.z<1.40 and ax<.40): continue
        nb=[e.other_vert(v).co for e in v.link_edges]; c=sum(nb,Vector())/len(nb); L=sum((q-v.co).length for q in nb)/len(nb); d=(c-v.co).length/max(L,1e-6)
        N[v]=v.co.lerp(c,.5*smooth(.10,.35,d)+.06)
    for v,q in N.items(): fix+=(v.co-q).length>5e-4; v.co=q
# the suit is only a few thousand triangles: round it off along its own normals (curved PN edges, twice)
uvl=bm.loops.layers.uv.active; bm.normal_update(); bm.verts.index_update(); VX=[v.co.copy() for v in bm.verts]; NN=[v.normal.copy() for v in bm.verts]; FC=[([v.index for v in f.verts],[l[uvl].uv.copy() for l in f.loops]) for f in bm.faces]
for lim in (.0125,.0080):
    EF=collections.defaultdict(list); FN=[]
    for i,(f,_) in enumerate(FC):
        n=(VX[f[1]]-VX[f[0]]).cross(VX[f[2]]-VX[f[0]]); FN.append(n.normalized() if n.length>1e-14 else Vector())
        for a,b in zip(f,f[1:]+f[:1]): EF[(min(a,b),max(a,b))].append(i)
    M={}
    for (a,b),fs in EF.items():
        d=VX[b]-VX[a]
        if d.length<lim: continue
        m=(VX[a]+VX[b])/2; crease=len(fs)<2 or FN[fs[0]].dot(FN[fs[1]])<.55
        if not crease: o=(NN[b]*d.dot(NN[b])-NN[a]*d.dot(NN[a]))*.125; m=m+(o if o.length<d.length*.14 else o.normalized()*d.length*.14)
        VX.append(m); NN.append((NN[a]+NN[b]).normalized()); M[(a,b)]=len(VX)-1
    Q=[]
    for f,u in FC:
        k=[M.get((min(a,b),max(a,b))) for a,b in zip(f,f[1:]+f[:1])]; c=sum(x is not None for x in k); um=[(u[t]+u[(t+1)%3])/2 for t in range(3)]
        if c==0: Q.append((f,u)); continue
        if c==3: Q+=[([f[0],k[0],k[2]],[u[0],um[0],um[2]]),([k[0],f[1],k[1]],[um[0],u[1],um[1]]),([k[2],k[1],f[2]],[um[2],um[1],u[2]]),([k[0],k[1],k[2]],um)]; continue
        if c==1: t=next(t for t in range(3) if k[t] is not None)
        else: t=(next(t for t in range(3) if k[t] is None)+1)%3
        f=f[t:]+f[:t]; u=u[t:]+u[:t]; k=k[t:]+k[:t]; um=um[t:]+um[:t]
        if c==1: Q+=[([f[0],k[0],f[2]],[u[0],um[0],u[2]]),([k[0],f[1],f[2]],[um[0],u[1],u[2]])]
        else: Q+=[([k[0],f[1],k[1]],[um[0],u[1],um[1]]),([f[0],k[0],k[1]],[u[0],um[0],um[1]]),([f[0],k[1],f[2]],[u[0],um[1],u[2]])]
    FC=Q
bm.free(); mt=me.materials[0]; me=bpy.data.meshes.new('suit'); me.from_pydata(VX,[],[f for f,_ in FC]); me.materials.append(mt); ul=me.uv_layers.new(name='UVMap'); ul.data.foreach_set('uv',[c for _,u in FC for q in u for c in q]); B.data=me; print('suit tris',len(FC))
me.polygons.foreach_set('use_smooth',[True]*len(me.polygons)); me.update(); print('body v',len(me.vertices),'moved',fix)
T=BVHTree.FromPolygons([v.co for v in me.vertices],[p.vertices[:] for p in me.polygons])
def mid(x,z,y=None):
    a=T.ray_cast(Vector((x,-1,z)),Vector((0,1,0))); b=T.ray_cast(Vector((x,1,z)),Vector((0,-1,0)))
    return Vector((x,(a[0].y+b[0].y)/2 if a[0] and b[0] and y is None else (y or 0),z))
J={'pelvis':(0,-.010,.985),'spine_01':(0,-.022,1.030),'spine_02':(0,-.040,1.090),'spine_03':(0,-.044,1.160),'spine_04':(0,-.034,1.240),'spine_05':(0,-.016,1.325),'neck_01':(0,.012,1.445),'neck_02':(0,.004,1.488),'head':(0,-.004,1.532)}; PAR={'spine_01':'pelvis','spine_02':'spine_01','spine_03':'spine_02','spine_04':'spine_03','spine_05':'spine_04','neck_01':'spine_05','neck_02':'neck_01','head':'neck_02'}
H=lambda px,py:(.47+(px-1200)*.000275,.90-(py-400)*.000275)      # off the picture of the left hand
F={'thumb':[(1105,130),(1180,178),(1262,206),(1335,206)],'index':[(1222,352),(1268,404),(1318,455),(1388,512)],'middle':[(1180,398),(1226,468),(1266,540),(1310,624)],'ring':[(1120,408),(1142,486),(1164,566),(1192,664)],'pinky':[(1046,410),(1044,470),(1040,538),(1038,614)]}
for s,g in(('l',1),('r',-1)):
    J['clavicle_'+s]=(.018*g,-.004,1.400); PAR['clavicle_'+s]='spine_05'
    J['upperarm_'+s]=Vector((.150*g,.004,1.378)); J['lowerarm_'+s]=mid(.272*g,1.172)+Vector((0,.004,0)); J['hand_'+s]=mid(.412*g,.972)
    J['thigh_'+s]=(.098*g,-.012,.945); J['calf_'+s]=mid(.158*g,.545)+Vector((0,-.004,0)); J['foot_'+s]=mid(.190*g,.150)+Vector((0,.008,0)); J['ball_'+s]=(.192*g,-.072,.026); J['toe_'+s]=(.193*g,-.128,.010)
    PAR.update({'upperarm_'+s:'clavicle_'+s,'lowerarm_'+s:'upperarm_'+s,'hand_'+s:'lowerarm_'+s,'thigh_'+s:'pelvis','calf_'+s:'thigh_'+s,'foot_'+s:'calf_'+s,'ball_'+s:'foot_'+s,'toe_'+s:'ball_'+s})
    for f,P in F.items():
        for i,(px,py) in enumerate(P): x,z=H(px,py); n='%s_%02d_%s'%(f,i+1,s); J[n]=mid(x*g,z+(.004 if i==3 else 0)); PAR[n]='%s_%02d_%s'%(f,i,s) if i else 'hand_'+s
J={k:Vector(v) for k,v in J.items()}
for k in ('upperarm_l','lowerarm_l','hand_l','index_01_l','middle_04_l','thumb_01_l','calf_l','foot_l'): print(k,[round(c,3) for c in J[k]],[round(c,3) for c in J[k[:-1]+'r']])
ad=bpy.data.armatures.new('root'); ar=bpy.data.objects.new('RIG',ad); S.collection.objects.link(ar); bpy.context.view_layer.objects.active=ar; bpy.ops.object.mode_set(mode='EDIT'); CH=collections.defaultdict(list)
[CH[p].append(k) for k,p in PAR.items()]; NX={'pelvis':'spine_01','spine_05':'neck_01','hand_l':'middle_01_l','hand_r':'middle_01_r'}
order=[]; 
def add(k):
    if k in order: return
    if k in PAR: add(PAR[k])
    order.append(k)
[add(k) for k in J]
for k in order:
    b=ad.edit_bones.new(k); b.head=J[k]; n=NX.get(k) or (CH[k][0] if CH[k] else None); b.tail=J[n] if n else (J[k]+Vector((0,0,.16)) if k=='head' else J[k]+(J[k]-J[PAR[k]])*.3); b.parent=ad.edit_bones.get(PAR.get(k,'')); b.use_deform=not(k.startswith('toe') or '_04_' in k or k=='head' or k.startswith('neck_02'))
bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.object.select_all(action='DESELECT'); B.select_set(True); ar.select_set(True); bpy.context.view_layer.objects.active=ar; bpy.ops.object.parent_set(type='ARMATURE_AUTO')
# weights: the jacket's skirt stays with the hips, the collar with the chest; then relaxed a little so nothing creases
GI={g.name:g.index for g in B.vertex_groups}; NM={i:n for n,i in GI.items()}; WT=[{NM[g.group]:g.weight for g in v.groups if g.weight>.001} for v in me.vertices]; ADJ=[[] for _ in me.vertices]
for e in me.edges: ADJ[e.vertices[0]].append(e.vertices[1]); ADJ[e.vertices[1]].append(e.vertices[0])
# what's jacket: from the hem up. The hem is an edge that the surface turns under, so go by how far out it is from the legs' own trousers
def mixw(d,e,t):
    o=collections.defaultdict(float)
    for k,w in d.items(): o[k]+=w*(1-t)
    for k,w in e.items(): o[k]+=w*t
    return o
for i,v in enumerate(me.vertices):
    z=v.co.z; d=WT[i]; t=sum(d.values()) or 1; d={k:w/t for k,w in d.items()}
    if abs(v.co.x)<.27 and z>.93 and z<1.10: d=mixw(d,{'pelvis':1.},.85*smooth(.955,1.0,z)*smooth(1.09,1.04,z))
    if abs(v.co.x)<.075 and z>1.40: d=mixw({k:w for k,w in d.items()},{'spine_05':1.},1-smooth(1.485,1.53,z)*.25)     # her collar doesn't follow her head
    WT[i]=dict(d)
for it in range(5):
    Q=[]
    for i,d in enumerate(WT):
        fing=any(k.split('_')[0] in ('index','middle','ring','pinky','thumb') for k in d); a_=.25 if fing else .5; o=collections.defaultdict(float)
        for k,w in d.items(): o[k]+=w*(1-a_)
        for j in ADJ[i]:
            for k,w in WT[j].items(): o[k]+=w*a_/len(ADJ[i])
        Q.append(dict(o))
    WT=Q
for g in list(B.vertex_groups): B.vertex_groups.remove(g)
VG={k:B.vertex_groups.new(name=k) for k in order}
for i,d in enumerate(WT):
    d=sorted(d.items(),key=lambda q:-q[1])[:6]; t=sum(w for _,w in d)
    for k,w in d:
        if w/t>.004: VG[k].add([i],w/t,'REPLACE')
G={g.index:g.name for g in B.vertex_groups}; no=[v.index for v in me.vertices if sum(g.weight for g in v.groups)<.01]; print('no weight',len(no)); c=collections.Counter()
for v in me.vertices:
    if v.groups: c[G[max(v.groups,key=lambda g:g.weight).group]]+=1
print(dict(c)); bpy.ops.wm.save_as_mainfile(filepath='/tmp/v1.blend')
