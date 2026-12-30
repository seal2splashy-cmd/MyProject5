"""build_motes_blender.py - dust in the air: so many flat specks in a box five metres across. The material (air_ue59.py) turns them to face you and lets them drift.   python build_motes_blender.py <out dir>
UV 0: which corner of its speck this is. Colour: three numbers for each speck. Where it is: where it is."""
import os
import random
import sys

import bpy
import bmesh

BOX, MANY = 500., 3000                                                      # cm
bpy.ops.wm.read_factory_settings(use_empty=True)
r = random.Random(5)
b = bmesh.new()
uv, col = b.loops.layers.uv.new("UVMap"), b.loops.layers.color.new("Col")
for _ in range(MANY):
    p = [r.uniform(-.5, .5) * BOX / 100. for _ in range(3)]
    c = (r.random(), r.random(), r.random(), 1)
    V = [b.verts.new((p[0] + x * 1e-4, p[1], p[2] + y * 1e-4)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    f = b.faces.new(V)
    for l, q in zip(f.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
        l[uv].uv, l[col] = q, c
m = bpy.data.meshes.new("SM_AH_Motes")
b.to_mesh(m)
m.materials.append(bpy.data.materials.new("motes"))
o = bpy.data.objects.new(m.name, m)
bpy.context.scene.collection.objects.link(o)
o.select_set(True)
bpy.ops.export_scene.fbx(filepath=os.path.join(sys.argv[-1], "SM_AH_Motes.fbx"), use_selection=True, object_types={"MESH"}, bake_anim=False, mesh_smooth_type="FACE", colors_type="LINEAR", axis_forward="-Z", axis_up="Y", apply_scale_options="FBX_SCALE_NONE")
print(len(m.polygons))
