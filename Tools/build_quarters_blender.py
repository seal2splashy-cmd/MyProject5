"""build_quarters_blender.py - everything the second floor is made of -> Assets/Quarters/SM_AH_Q_*.fbx
    python build_quarters_blender.py <output folder> [name ...]        rooms: room_canteen   street: street_n   props: see quarters_props.py
Same rules as build_hospital_props_blender.py (metres, origin on the floor, material slots, R grime G rust B blood); its slots work here too, and those starting q_ are this floor's own."""
import json, os, sys
import bpy
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import build_hospital_props_blender as B
Q = ["q_carpet", "q_paper_a", "q_paper_b", "q_wood", "q_lino", "q_pooltile", "q_poolfloor", "q_kitchentile", "q_paving", "q_brick", "q_ceiling", "q_turf", "q_velvet", "q_concrete", "q_plaster", "q_green", "q_boards", "q_black", "q_coping", "q_trim",
     "q_orange", "q_cream", "q_brown", "q_quilt", "q_iron", "q_leaf", "q_signs", "q_sky", "q_mural_a", "q_mural_b", "q_mural_c", "q_screen", "q_globe", "q_blind", "q_shade", "q_flame", "q_wax", "q_white", "q_window"]
B.SLOTS += [q for q in Q if q not in B.SLOTS]
import quarters_plan as P, quarters_rooms as R, quarters_props as QP

def make(name):
    if name.startswith("room_"): return R.shell(name[5:], B.SLOTS).mesh("SM_AH_Q_Room_" + name[5:])
    return PROPS[name]()
PROPS = QP.make(B)
NAMES = ["room_" + r for r in P.ROOMS] + list(PROPS)
def export(ob, out):
    bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob; bpy.ops.object.material_slot_remove_unused()
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, ob.name + ".fbx"), use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE", axis_forward="-Z", axis_up="Y", mesh_smooth_type="FACE", colors_type="LINEAR", bake_anim=False, add_leaf_bones=False)
if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); bpy.ops.wm.read_factory_settings(use_empty=True); n = 0
    for k in sys.argv[2:] or NAMES:
        ob = make(k); t = sum(len(p.vertices) - 2 for p in ob.data.polygons); n += t; export(ob, out); print("%-34s %7d tris  %.2f x %.2f x %.2f m" % (ob.name, t, *ob.dimensions), flush=True); bpy.data.objects.remove(ob)
    print("total", n)
    if {"street_n", "street_s"} <= set(sys.argv[2:] or NAMES): json.dump(sorted(QP.make.WINDOWS), open(os.path.join(HERE, "quarters_windows.json"), "w")); print(len(QP.make.WINDOWS), "windows with a light in")     # for quarters_layout.py
