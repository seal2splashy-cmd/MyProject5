"""Turn the Glock 21-S1 download (CGTrader, sribnyjslavik, royalty-free) into game-ready pistol parts.

Input (git-ignored, licensed - don't commit it): Assets/ThirdParty/Glock21/Glock+21-S1.fbx
Output (also git-ignored):                       Assets/ThirdParty/Glock21/Processed/
  SM_AH_G21_Frame.fbx    frame + controls + recoil spring (the part the hands hold)
  SM_AH_G21_Slide.fbx    slide (moves back on every shot, locks back on empty)
  SM_AH_G21_Trigger.fbx  trigger (origin on its pivot, so it can rotate)
  SM_AH_G21_Mag.fbx      magazine + rounds (drops on reloads)
  g21_report.json        real-world measurements the C++ uses (AGun)

The model is a rigged mesh (bones Body, Slide, Trigger base/child, Mag, Barrel, Spring, Button 1/2) with
a 28-frame shot. This script:
  - bakes the rest pose, splits the mesh into parts by each vertex's strongest bone,
  - scales it to a real Glock 21 (205 mm long) in Unreal's frame (+X muzzle, +Z up, cm),
  - MEASURES the grip from exact cross-sections (width, front-to-back depth, rake), the trigger guard,
    bore, sights and slide travel (from the shot animation), and puts the pivot where AGun expects it:
    the grip axis at middle-finger height (just under the trigger guard) lands at GripOffset (-3, 0, -7).

Run:  blender -b -P Tools/prepare_glock21_blender.py     (or with the pip 'bpy' module: python3 <this>)
Then run Tools/import_glock21_ue59.py in the Unreal editor.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector

LENGTH_CM = 20.5          # Glock 21 Gen4 overall length
CM = 0.01
GRIP_OFFSET = Vector((-3.0, 0.0, -7.0))   # cm, where AGun puts the firing hand's grip point

PARTS = {   # part -> bones whose vertices it takes
    "Frame": ["Body", "Button 1", "Button 2", "Spring"],
    "Slide": ["Slide"],
    "Trigger": ["Trigger base", "Trigger child"],
    "Mag": ["Mag"],
}


def root_dir():
    for a in sys.argv:
        if a.endswith("prepare_glock21_blender.py") and os.path.isfile(a):
            return os.path.dirname(os.path.dirname(os.path.abspath(a)))
    here = os.path.abspath(__file__)
    return os.path.dirname(os.path.dirname(here))


ROOT = os.environ.get("AH_PROJECT_ROOT") or root_dir()
SRC = os.environ.get("AH_G21_FBX") or os.path.join(ROOT, "Assets", "ThirdParty", "Glock21", "Glock+21-S1.fbx")
OUT = os.environ.get("AH_G21_OUT") or os.path.join(ROOT, "Assets", "ThirdParty", "Glock21", "Processed")


def log(msg):
    print("[G21] " + msg, flush=True)


# --------------------------------------------------------------------------- load + split

def load():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=SRC)
    mesh = next(o for o in bpy.data.objects if o.type == 'MESH')
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    return mesh, arm


def slide_travel_units(arm):
    """Largest rearward slide offset in the shot animation (armature units), and its frame."""
    act = arm.animation_data.action if arm.animation_data else None
    if not act:
        return 0.0, 0
    pb = arm.pose.bones["Slide"]
    rest = (arm.matrix_world @ pb.bone.matrix_local).translation.copy()
    best, best_f = 0.0, 0
    f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
    for f in range(f0, f1 + 1):
        bpy.context.scene.frame_set(f)
        now = (arm.matrix_world @ pb.matrix).translation
        d = (rest - now).length
        if d > best:
            best, best_f = d, f
    bpy.context.scene.frame_set(f0)
    return best, best_f


def bake_rest(mesh, arm):
    arm.data.pose_position = 'REST'
    bpy.context.view_layer.update()
    for m in list(mesh.modifiers):
        mesh.modifiers.remove(m)
    mw = mesh.matrix_world.copy()
    mesh.parent = None
    mesh.data.transform(mw)
    mesh.matrix_world = Matrix.Identity(4)


def split(mesh):
    import bmesh
    names = {g.index: g.name for g in mesh.vertex_groups}
    owner = np.full(len(mesh.data.vertices), -1)
    for v in mesh.data.vertices:
        if v.groups:
            g = max(v.groups, key=lambda e: e.weight)
            owner[v.index] = g.group
    part_of_group = {}
    for part, bones in PARTS.items():
        for gi, gn in names.items():
            if gn in bones:
                part_of_group[gi] = part
    parts = {}
    for part in PARTS:
        obj = mesh.copy()
        obj.data = mesh.data.copy()
        obj.name = obj.data.name = "SM_AH_G21_" + part
        bpy.context.collection.objects.link(obj)
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bm.verts.ensure_lookup_table()
        kill = [bm.verts[i] for i in range(len(bm.verts))
                if part_of_group.get(owner[i], "Frame") != part]
        bmesh.ops.delete(bm, geom=kill, context='VERTS')
        bm.to_mesh(obj.data)
        bm.free()
        obj.vertex_groups.clear()
        parts[part] = obj
        log("%-8s %6d verts  materials %s" % (part, len(obj.data.vertices),
                                                sorted({obj.data.materials[p.material_index].name for p in obj.data.polygons})))
    bpy.data.objects.remove(mesh)
    return parts


def verts(obj):
    co = np.empty(len(obj.data.vertices) * 3)
    obj.data.vertices.foreach_get("co", co)
    return co.reshape(-1, 3)


def all_verts(parts):
    return np.concatenate([verts(o) for o in parts.values() if len(o.data.vertices)])


def transform_all(parts, m):
    for o in parts.values():
        o.data.transform(m)
        o.data.update()


# --------------------------------------------------------------------------- measuring

def slice_outlines(obj, z):
    """Exact horizontal section at height z: (xmin, xmax, ymin, ymax) of each closed outline."""
    me = obj.data
    me.calc_loop_triangles()
    tv = np.empty(len(me.loop_triangles) * 3, dtype=np.int64)
    me.loop_triangles.foreach_get("vertices", tv)
    p = verts(obj)
    _, canon = np.unique(np.round(p / 1e-6).astype(np.int64), axis=0, return_inverse=True)
    canon = canon.ravel()
    tv = canon[tv].reshape(-1, 3)
    q = np.empty((canon.max() + 1, 3))
    q[canon] = p
    above = q[tv, 2] > z
    crossing = above.any(1) & ~above.all(1)
    parent = {}

    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    pts = {}
    for tri in tv[crossing]:
        cut = []
        for i, j in ((0, 1), (1, 2), (2, 0)):
            a, b = tri[i], tri[j]
            if (q[a, 2] > z) != (q[b, 2] > z):
                t = (z - q[a, 2]) / (q[b, 2] - q[a, 2])
                key = (min(a, b), max(a, b))
                pts[key] = q[a, :2] + t * (q[b, :2] - q[a, :2])
                cut.append(key)
        if len(cut) == 2:
            parent[find(cut[0])] = find(cut[1])
    loops = {}
    for key, xy in pts.items():
        loops.setdefault(find(key), []).append(xy)
    out = []
    for v in loops.values():
        if len(v) > 2:
            a = np.array(v)
            out.append((a[:, 0].min(), a[:, 0].max(), a[:, 1].min(), a[:, 1].max()))
    return sorted(out)


def measure(parts):
    frame = parts["Frame"]
    p = all_verts(parts)
    fp = verts(frame)
    zmin = fp[:, 2].min()
    slide = verts(parts["Slide"])
    xmax = float(p[:, 0].max())
    # Bore: the barrel crown. The barrel lives in the frame part ("Barrel and etc." material, which also
    # holds the recoil guide rod under it): take that material's front 8 mm, drop the guide rod, centre.
    def mat_verts(obj, prefix):
        idx = [i for i, mt in enumerate(obj.data.materials) if mt and mt.name.startswith(prefix)]
        vs = sorted({v for poly in obj.data.polygons if poly.material_index in idx for v in poly.vertices})
        return verts(obj)[vs] if vs else np.zeros((0, 3))
    bm = mat_verts(frame, "Barrel")
    crown = bm[(bm[:, 0] > bm[:, 0].max() - 0.8) & (np.abs(bm[:, 1]) < 0.9)]
    crown = crown[crown[:, 2] > crown[:, 2].max() - 1.9]
    bore_z = 0.5 * (crown[:, 2].min() + crown[:, 2].max())
    # Sights ride on the slide ("Barrel and etc." there = the sight posts): front post top = sight line
    sights = mat_verts(parts["Slide"], "Barrel")
    front_post = sights[sights[:, 0] > sights[:, 0].max() - 1.5]
    slide_bottom = slide[:, 2].min()

    # Grip outline per height (the rear-most, widest outline); the trigger guard shows up as a
    # separate outline in front of the grip.
    rows = []
    guard_bottom = None
    for z in np.arange(zmin + 1.0, slide_bottom, 0.1):
        outl = [o for o in slice_outlines(frame, z) if o[1] - o[0] > 0.5]
        if not outl:
            continue
        grip = outl[0]
        in_front = [o for o in outl[1:] if o[0] > grip[1] + 0.2]
        if in_front and guard_bottom is None:
            guard_bottom = z
        rows.append((z, grip[0], grip[1], grip[2], grip[3], bool(in_front)))
    rows = np.array(rows, dtype=float)
    if guard_bottom is None:
        guard_bottom = zmin + 0.6 * (slide_bottom - zmin)
    below = rows[(rows[:, 0] > zmin + 1.5) & (rows[:, 0] < guard_bottom - 0.3)]
    centres_x = 0.5 * (below[:, 1] + below[:, 2])
    fit = np.polyfit(below[:, 0], centres_x, 1)                 # x = a*z + b along the grip
    axis = Vector((fit[0], 0.0, 1.0)).normalized()

    # Middle finger: right under the trigger guard (its centre ~1 cm below the guard)
    hand_z = guard_bottom - 1.0
    r = rows[np.argmin(np.abs(rows[:, 0] - hand_z))]
    grip_pt = Vector((float(np.polyval(fit, hand_z)), 0.5 * (r[3] + r[4]), hand_z))
    depth_horiz = r[2] - r[1]
    width = r[4] - r[3]
    # the section perpendicular to the raked axis is a little shorter than the horizontal one
    depth = depth_horiz * math.cos(math.atan(abs(fit[0])))

    # Web of the hand: as high as possible on the backstrap = just under the slide at the rear
    beaver_z = slide_bottom
    sight_z = front_post[:, 2].max() if len(front_post) else slide[:, 2].max()

    trig = verts(parts["Trigger"])
    mag = verts(parts["Mag"])
    return dict(
        length=float(p[:, 0].max() - p[:, 0].min()),
        width=float(p[:, 1].max() - p[:, 1].min()),
        height=float(p[:, 2].max() - p[:, 2].min()),
        grip_point=grip_pt, grip_axis=axis, grip_width=float(width), grip_depth=float(depth),
        guard_bottom=float(guard_bottom), beavertail_z=float(beaver_z),
        muzzle=Vector((float(xmax), 0.0, float(bore_z))), bore_z=float(bore_z), sight_z=float(sight_z),
        trigger_face=Vector((float(trig[:, 0].min()), 0.0, float(np.median(trig[:, 2])))),
        mag_bottom=float(mag[:, 2].min()),
    )


# --------------------------------------------------------------------------- export

def export(obj, path):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    # Mesh is in cm-as-units here: export with 0.01 scale so Unreal reads centimetres.
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'},
                             mesh_smooth_type='FACE', path_mode='STRIP', embed_textures=False,
                             add_leaf_bones=False, bake_anim=False, axis_forward='-Z', axis_up='Y',
                             global_scale=0.01, apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL')


def main():
    os.makedirs(OUT, exist_ok=True)
    mesh, arm = load()
    travel_u, travel_f = slide_travel_units(arm)
    bake_rest(mesh, arm)
    parts = split(mesh)
    bpy.data.objects.remove(arm)

    # Real size, in centimetres (1 unit = 1 cm from here on)
    p = all_verts(parts)
    size = p.max(0) - p.min(0)
    if not (size[0] > size[2] > size[1]):
        raise RuntimeError("unexpected orientation, size %s" % size)
    s = LENGTH_CM / size[0]
    transform_all(parts, Matrix.Scale(s, 4))
    travel_cm = travel_u * s
    log("scale x%.4f  ->  %.1f x %.1f x %.1f cm" % (s, *(all_verts(parts).max(0) - all_verts(parts).min(0))))

    m = measure(parts)
    shift = GRIP_OFFSET - m["grip_point"]
    transform_all(parts, Matrix.Translation(shift))
    for k in ("grip_point", "muzzle", "trigger_face"):
        m[k] = m[k] + shift
    for k in ("guard_bottom", "beavertail_z", "bore_z", "sight_z", "mag_bottom"):
        m[k] += shift.z

    # The trigger rotates about its top (where it hangs from the frame)
    trig = parts["Trigger"]
    tp = verts(trig)
    pivot = Vector((float(tp[:, 0].mean()), 0.0, float(tp[:, 2].max())))
    trig.data.transform(Matrix.Translation(-pivot))

    for name, obj in parts.items():
        if len(obj.data.vertices):
            export(obj, os.path.join(OUT, "SM_AH_G21_%s.fbx" % name))

    # Unreal frame: FBX import flips Y; the gun is symmetric about Y=0 so only the sign of y matters
    def ue(v):
        return [round(v[0], 3), round(-v[1], 3), round(v[2], 3)]

    report = {
        "length_cm": round(m["length"], 2), "width_cm": round(m["width"], 2), "height_cm": round(m["height"], 2),
        "grip_offset": ue(m["grip_point"]), "grip_axis": ue(m["grip_axis"]),
        "grip_half_width_cm": round(m["grip_width"] * 0.5, 2), "grip_half_depth_cm": round(m["grip_depth"] * 0.5, 2),
        "guard_bottom_z": round(m["guard_bottom"], 2), "beavertail_z": round(m["beavertail_z"], 2),
        "muzzle": ue(m["muzzle"]), "bore_z": round(m["bore_z"], 2), "sight_z": round(m["sight_z"], 2),
        "trigger_face": ue(m["trigger_face"]), "trigger_pivot": ue(pivot), "mag_bottom_z": round(m["mag_bottom"], 2),
        "slide_travel_cm": round(travel_cm, 2), "slide_travel_frame": travel_f,
    }
    with open(os.path.join(OUT, "g21_report.json"), "w") as f:
        json.dump(report, f, indent=2)
    for k, v in report.items():
        log("%-20s %s" % (k, v))


main()
