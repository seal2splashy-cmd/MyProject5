"""the hat man: a shape, 2.05 m with the hat on, feet at 0, facing -Y"""
import bpy,sys
from mathutils import Vector as V
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath='in/Hat-Man.glb')
O=[o for o in bpy.data.objects if o.type=='MESH']; bpy.context.view_layer.objects.active=O[0]
for o in O: o.select_set(True)
if len(O)>1: bpy.ops.object.join()
o=bpy.context.object; bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM'); bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
print('faces',len(o.data.polygons)); n=len(o.data.polygons)
if n>16000: m=o.modifiers.new('d','DECIMATE'); m.ratio=16000/n; bpy.ops.object.modifier_apply(modifier='d')
X=[v.co for v in o.data.vertices]; lo=[min(c[i] for c in X) for i in range(3)]; hi=[max(c[i] for c in X) for i in range(3)]; print(lo,hi); s=2.05/(hi[2]-lo[2])
for v in o.data.vertices: v.co=(v.co-V(((lo[0]+hi[0])/2,(lo[1]+hi[1])/2,lo[2])))*s
o.name=o.data.name='SM_AH_Q_Hat_Man'; o.data.materials.clear(); o.data.materials.append(bpy.data.materials.new('hat')); [p.__setattr__('use_smooth',True) for p in o.data.polygons]
bpy.ops.export_scene.fbx(filepath='/mnt/user-data/outputs/pcdev/people/SM_AH_Q_Hat_Man.fbx',use_selection=False,object_types={'MESH'},axis_forward='-Z',axis_up='Y',mesh_smooth_type='FACE')
sc=bpy.context.scene; sc.render.engine='BLENDER_WORKBENCH'; sc.display.shading.light='FLAT'; w=bpy.data.worlds.new('w'); sc.world=w; sc.display.shading.color_type='SINGLE'; sc.display.shading.single_color=(0,0,0); sc.display.shading.background_type='VIEWPORT'; sc.display.shading.background_color=(.6,.6,.6)
c=bpy.data.cameras.new('c'); c.type='ORTHO'; c.ortho_scale=2.3; k=bpy.data.objects.new('c',c); sc.collection.objects.link(k); sc.camera=k; sc.render.resolution_x=sc.render.resolution_y=500
import math
for i,(a) in enumerate((0,90)):
    k.location=(5*math.sin(math.radians(a)),-5*math.cos(math.radians(a)),1.02); k.rotation_euler=(math.pi/2,0,math.radians(a)); sc.render.filepath='/tmp/hat%d.png'%i; bpy.ops.render.render(write_still=True)
