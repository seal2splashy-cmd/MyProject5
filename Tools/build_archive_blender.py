"""build_archive_blender.py - everything the fourth floor is made of -> Assets/Archive/SM_AH_A_*.fbx
    python build_archive_blender.py <output folder> [name ...]        rooms: room_stack   props: see archive_props.py"""
import os, sys
import bpy
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import build_quarters_blender as QB
B = QB.B
import archive_layout as Y
B.SLOTS += [q for q in list(Y.LOOKS) + list(Y.PICTURES) + ["f_hazard", "f_grate", "f_hair", "f_burlap", "f_muslin", "f_bone"] if q not in B.SLOTS]
import archive_rooms as R, archive_plan as P, archive_props as AP
PROPS = AP.make(B); NAMES = ["room_" + r for r in P.BUILT] + list(PROPS)
def make(name): return R.shell(name[5:], B.SLOTS).mesh("SM_AH_A_Room_" + name[5:]) if name.startswith("room_") else PROPS[name]()
if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); bpy.ops.wm.read_factory_settings(use_empty=True); n = 0
    for k in sys.argv[2:] or NAMES:
        ob = make(k); t = sum(len(p.vertices) - 2 for p in ob.data.polygons); n += t; QB.export(ob, out); print("%-28s %7d tris  %.2f x %.2f x %.2f m" % (ob.name, t, *ob.dimensions), flush=True); bpy.data.objects.remove(ob)
    print("total", n)
