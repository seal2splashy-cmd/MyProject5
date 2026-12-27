"""build_farm_blender.py - everything the third floor is made of -> Assets/Farm/SM_AH_F_*.fbx
    python3 farm_growths.py <folder>;  AH_GROWN=<folder> python build_farm_blender.py <output folder> [name ...]        rooms: room_hall_a   props: see farm_props.py"""
import os, sys
import bpy
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import build_quarters_blender as QB
B = QB.B
F = ["f_panel", "f_resin", "f_white", "f_grate", "f_soil", "f_skin", "f_flesh", "f_sheet", "f_hazard", "f_burlap", "f_muslin", "f_signs", "f_chart", "f_plastic", "f_lamp", "f_dead", "f_bone", "f_gut", "f_frost", "f_ember", "f_strip", "f_smoked", "f_hair", "f_rot"]
B.SLOTS += [q for q in F if q not in B.SLOTS]
import farm_rooms as R, farm_plan as P, farm_props as FP
PROPS = FP.make(B); NAMES = ["room_" + r for r in P.ROOMS] + list(PROPS)
def make(name): return R.shell(name[5:], B.SLOTS).mesh("SM_AH_F_Room_" + name[5:]) if name.startswith("room_") else PROPS[name]()
if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); bpy.ops.wm.read_factory_settings(use_empty=True); n = 0
    for k in sys.argv[2:] or NAMES:
        ob = make(k); t = sum(len(p.vertices) - 2 for p in ob.data.polygons); n += t; QB.export(ob, out); print("%-28s %7d tris  %.2f x %.2f x %.2f m" % (ob.name, t, *ob.dimensions), flush=True); bpy.data.objects.remove(ob)
    print("total", n)
