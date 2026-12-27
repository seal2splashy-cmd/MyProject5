import bpy,sys,math
from mathutils import Vector as V
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/The-Table.glb')
O=[o for o in bpy.data.objects if o.type=='MESH']; bpy.context.view_layer.objects.active=O[0]
for o in O: o.select_set(True)
if len(O)>1: bpy.ops.object.join()
o=bpy.context.object; bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM'); bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
print('faces',len(o.data.polygons),len(o.data.vertices))
import bmesh
# meshy splits vertices on uv seams: weld first or it tears
b=bmesh.new(); b.from_mesh(o.data); bmesh.ops.remove_doubles(b,verts=b.verts,dist=1e-6); b.to_mesh(o.data); b.free(); print('welded',len(o.data.vertices))
m=o.modifiers.new('d','DECIMATE'); m.ratio=90000/len(o.data.polygons); m.use_collapse_triangulate=True; bpy.ops.object.modifier_apply(modifier='d')
X=[v.co for v in o.data.vertices]; print('now',len(o.data.polygons),[round(min(c[i] for c in X),3) for i in range(3)],[round(max(c[i] for c in X),3) for i in range(3)])
bpy.ops.wm.save_as_mainfile(filepath='out/table0.blend')
