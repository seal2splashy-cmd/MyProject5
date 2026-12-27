"""the farm's things that came out of Meshy -> Saved/dev/farm: thinned, real size, origin on the floor (or where it hangs from), one FBX and three pictures each"""
import bpy,sys,os
OUT='/mnt/user-data/outputs/pcdev/farm/'; os.makedirs(OUT,exist_ok=True)
for n,f,s in (('Meat',45000,1.),('HeartPlant',50000,1.),('EarPlant',24000,1.),('Root',40000,1.)):
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/%s.glb'%n); O=[o for o in bpy.data.objects if o.type=='MESH']; bpy.context.view_layer.objects.active=O[0]; [o.select_set(True) for o in O]
    if len(O)>1: bpy.ops.object.join()
    o=bpy.context.object; bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM'); bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    import bmesh; b=bmesh.new(); b.from_mesh(o.data); bmesh.ops.remove_doubles(b,verts=b.verts,dist=1e-6); b.to_mesh(o.data); b.free()
    m=o.modifiers.new('d','DECIMATE'); m.ratio=f/len(o.data.polygons); bpy.ops.object.modifier_apply(modifier='d'); [setattr(p,'use_smooth',True) for p in o.data.polygons]
    if n=='Root': [setattr(v.co,'x',v.co.x+1.5) for v in o.data.vertices]
    o.name=o.data.name='SM_AH_F_X_'+n; o.data.materials.clear(); o.data.materials.append(bpy.data.materials.new('x_'+n)); bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.export_scene.fbx(filepath=OUT+o.name+'.fbx',use_selection=True,object_types={'MESH'},apply_unit_scale=True,apply_scale_options='FBX_SCALE_NONE',axis_forward='-Z',axis_up='Y',mesh_smooth_type='FACE',bake_anim=False); print(n,len(o.data.polygons),flush=True)
