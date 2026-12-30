import bpy,sys,bmesh
for a in sys.argv[1:]:
    n,f=a.split(':'); f=int(f); bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='/home/claude/ffoes/in/%s.glb'%n); O=[o for o in bpy.data.objects if o.type=='MESH']; bpy.context.view_layer.objects.active=O[0]; [o.select_set(True) for o in O]
    if len(O)>1: bpy.ops.object.join()
    o=bpy.context.object; bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM'); bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
    b=bmesh.new(); b.from_mesh(o.data); bmesh.ops.remove_doubles(b,verts=b.verts,dist=1e-6); b.to_mesh(o.data); b.free()
    m=o.modifiers.new('d','DECIMATE'); m.ratio=f/len(o.data.polygons); bpy.ops.object.modifier_apply(modifier='d'); [setattr(p,'use_smooth',True) for p in o.data.polygons]
    for e in list(bpy.data.objects):
        if e is not o: bpy.data.objects.remove(e)
    bpy.ops.export_scene.gltf(filepath='in/%s.glb'%n,export_format='GLB'); print(n,len(o.data.polygons),[tuple(i.size) for i in bpy.data.images],flush=True)
