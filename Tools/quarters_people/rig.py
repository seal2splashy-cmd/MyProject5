"""rig.py: the draped people -> SKM_AH_Q_Hooded_<Sit|Hunch|Kneel>.fbx (bones that rest the way they sit), and the two empty blankets"""
import bpy,bmesh,sys,math,os
import numpy as np
from mathutils import Vector as V,Matrix
from scipy.spatial import cKDTree
OUT='/home/claude/extra/fbx/'; os.makedirs(OUT,exist_ok=True)
def export(objs,path,arm):
    for e in bpy.data.objects: e.select_set(e in objs)
    bpy.context.view_layer.objects.active=objs[0]; bpy.ops.export_scene.fbx(filepath=path,use_selection=True,object_types={'ARMATURE','MESH','EMPTY'} if arm else {'MESH'},add_leaf_bones=False,bake_anim=False,mesh_smooth_type='FACE',axis_forward='-Z',axis_up='Y',use_armature_deform_only=False)
def fresh(n):
    m=bpy.data.materials.get(n) or bpy.data.materials.new(n); return m
for kind in sys.argv[1:]:
    bpy.ops.wm.open_mainfile(filepath='/home/claude/extra/out/%s_sim.blend'%kind); sc=bpy.context.scene; cl=bpy.data.objects['blanket']; A=next(o for o in bpy.data.objects if o.type=='ARMATURE'); ob=next(o for o in bpy.data.objects if o.name.startswith('SKM_AH_Q_Extra')); W=A.matrix_world.copy()
    # a blanket has a thickness, and its edge shows
    bm=bmesh.new(); bm.from_mesh(cl.data); 
    for _ in range(2): bmesh.ops.smooth_vert(bm,verts=bm.verts,factor=.35,use_axis_x=True,use_axis_y=True,use_axis_z=True)
    bm.to_mesh(cl.data); bm.free(); cl.data.materials.clear(); cl.data.materials.append(fresh('blanket'))
    if kind in('Floor','Pew'):
        cl.name='SM_AH_Q_Blanket_'+kind; cl.data.name=cl.name; sc.unit_settings.scale_length=1.; export([cl],OUT+cl.name+'.fbx',False); print(kind,len(cl.data.vertices)); continue
    # his arms, chest and head are under there where nobody'll see: only the legs stay
    dg=bpy.context.evaluated_depsgraph_get(); me=bpy.data.meshes.new_from_object(ob.evaluated_get(dg),preserve_all_data_layers=True,depsgraph=dg); me.transform(ob.matrix_world); legs=bpy.data.objects.new('legs',me); sc.collection.objects.link(legs)
    for g in ob.vertex_groups: legs.vertex_groups.new(name=g.name)
    names=[g.name for g in ob.vertex_groups]; keep={names.index(k) for k in names if k.split('_')[0] in('pelvis','thigh','calf','foot','ball')}; WT=np.zeros((len(me.vertices),len(names)))
    for v in me.vertices:
        for g in v.groups: WT[v.index,g.group]=g.weight
    P=np.array([v.co[:] for v in me.vertices]); arm=cKDTree(P); X=np.array([v.co[:] for v in cl.data.vertices])
    # the wool goes with what it's lying on; what hangs clear of him hangs from his hips, which don't move
    d,i=arm.query(X,k=12); w=np.exp(-(d/.07)**2)+1e-9; w/=w.sum(1,keepdims=True); BW=(WT[i]*w[:,:,None]).sum(1); f=np.exp(-(np.maximum(d[:,0]-.02,0)/.13)**2)[:,None]; pel=names.index('pelvis'); BW*=f; BW[:,pel]+=1-f[:,0]
    for k in('clavicle','upperarm','lowerarm','hand'):                                  # arms keep still under it: with the chest
        for s in('_l','_r'): j=names.index(k+s); BW[:,names.index('spine_04')]+=BW[:,j]; BW[:,j]=0
    E=np.empty(len(cl.data.edges)*2,int); cl.data.edges.foreach_get('vertices',E); E=E.reshape(-1,2)
    for _ in range(40):
        S=np.zeros_like(BW); c=np.zeros(len(BW)); np.add.at(S,E[:,0],BW[E[:,1]]); np.add.at(S,E[:,1],BW[E[:,0]]); np.add.at(c,E[:,0],1); np.add.at(c,E[:,1],1); BW=.5*BW+.5*S/c[:,None]
    t=np.argsort(-BW,1)[:,4:]; np.put_along_axis(BW,t,0,1); BW/=BW.sum(1,keepdims=True)
    for n in names: cl.vertex_groups.new(name=n) if n not in cl.vertex_groups else None
    for j,n in enumerate(names):
        g=cl.vertex_groups[n]
        for q in np.nonzero(BW[:,j]>.004)[0]: g.add([int(q)],float(BW[q,j]),'REPLACE')
    bm=bmesh.new(); bm.from_mesh(me); bm.verts.ensure_lookup_table(); drop=[v for v in bm.verts if WT[v.index][list(keep)].sum()<.5]; bmesh.ops.delete(bm,geom=drop,context='VERTS'); bm.to_mesh(me); bm.free()
    bpy.ops.object.select_all(action='DESELECT'); bpy.context.view_layer.objects.active=legs; legs.select_set(True); md=legs.modifiers.new('d','DECIMATE'); md.ratio=.35; bpy.ops.object.modifier_apply(modifier='d')
    legs.data.materials.clear(); legs.data.materials.append(fresh('body')); 
    for m in legs.data.uv_layers: m.name='UVMap'
    bpy.ops.object.select_all(action='DESELECT'); cl.select_set(True); legs.select_set(True); bpy.context.view_layer.objects.active=cl; bpy.ops.object.join()
    for o in list(bpy.data.objects):
        if o not in(cl,A): bpy.data.objects.remove(o)
    # the way he's sitting is how the bones rest
    bpy.context.view_layer.objects.active=A; bpy.ops.object.mode_set(mode='POSE'); bpy.ops.pose.armature_apply(selected=False); bpy.ops.object.mode_set(mode='OBJECT')
    n='SKM_AH_Q_Hooded_'+kind; cl.data.transform(W.inverted()); cl.name=n; cl.data.name=n; cl.parent=A; cl.matrix_parent_inverse=Matrix(); cl.matrix_basis=Matrix(); md=cl.modifiers.new('A','ARMATURE'); md.object=A
    for p in cl.data.polygons: p.use_smooth=True
    bpy.ops.wm.save_as_mainfile(filepath='/home/claude/extra/out/%s_rig.blend'%kind); export([A,cl],OUT+n+'.fbx',True); print(kind,len(cl.data.vertices),len(cl.data.polygons),[m.name for m in cl.data.materials],flush=True)
