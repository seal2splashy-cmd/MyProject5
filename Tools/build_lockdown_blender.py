"""build_lockdown_blender.py - everything the first floor is made of -> Assets/Lockdown/SM_AH_L_*.fbx
    python build_lockdown_blender.py <output folder> [name ...]        rooms: room_lock   props: see lockdown_props.py"""
import os, sys
import bpy
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import build_archive_blender as AB
QB, B = AB.QB, AB.B
import lockdown_layout as Y
B.SLOTS += [q for q in list(Y.LOOKS) + list(Y.PICTURES) + ["f_strip", "f_plastic", "f_gut", "f_flesh", "f_skin"] if q not in B.SLOTS]
import lockdown_rooms as R, lockdown_plan as P, lockdown_props as LP
PROPS = LP.make(B); NAMES = ["room_" + r for r in P.BUILT] + list(PROPS)
def make(name): return R.shell(name[5:], B.SLOTS).mesh("SM_AH_L_Room_" + name[5:]) if name.startswith("room_") else PROPS[name]()
if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); bpy.ops.wm.read_factory_settings(use_empty=True); n = 0
    for k in sys.argv[2:] or NAMES:
        ob = make(k); t = sum(len(p.vertices) - 2 for p in ob.data.polygons); n += t; QB.export(ob, out); print("%-28s %7d tris  %.2f x %.2f x %.2f m" % (ob.name, t, *ob.dimensions), flush=True); bpy.data.objects.remove(ob)
    print("total", n)
