"""build_arm_forms_blender.py - the sculpted arms (build_arm_forms.py) as fbx, with the vertex colours and three UV sets M_AH_CutFlesh reads.

    python build_arm_forms_blender.py <folder with spike.npz, club.npz> <output folder>        (the repo: Assets/ArmForms)
"""
import bpy, sys, os
import numpy as np

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
for name in ("spike", "club"):
    M = np.load(os.path.join(src, name + ".npz"))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    flip = np.array([.01, -.01, .01])                       # Unreal's y goes the other way
    V, N, T = M["V"] * flip, M["N"] * np.sign(flip), M["T"]
    a, b, c = V[T[:, 0]], V[T[:, 1]], V[T[:, 2]]
    if (np.cross(b - a, c - a) * N[T[:, 0]]).sum() < 0:
        T = T[:, ::-1]
    me = bpy.data.meshes.new("SM_AH_Arm_" + name.capitalize())
    me.from_pydata(V.tolist(), [], T.tolist())
    L = T.ravel()
    for k, (n, uv) in enumerate((("Across", M["A"]), ("Along", M["B"]), ("Seed", np.stack([np.full(len(V), float(M["S"])), np.zeros(len(V))], 1)))):
        q = uv[L].copy()
        q[:, 1] = 1 - q[:, 1]                               # the importer turns it over
        me.uv_layers.new(name=n).data.foreach_set("uv", q.astype(np.float32).ravel())
    col = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    col.data.foreach_set("color", np.hstack([M["C"][L], np.ones((len(L), 1))]).astype(np.float32).ravel())
    me.normals_split_custom_set_from_vertices(N.tolist())
    me.materials.append(bpy.data.materials.new("flesh"))
    ob = bpy.data.objects.new(me.name, me)
    bpy.context.collection.objects.link(ob)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, me.name + ".fbx"), use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="-Z", axis_up="Y",
                             mesh_smooth_type="FACE", colors_type="LINEAR", bake_anim=False, add_leaf_bones=False)
    print(me.name, len(V), len(T))
