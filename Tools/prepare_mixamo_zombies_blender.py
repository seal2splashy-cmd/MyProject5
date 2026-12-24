"""
prepare_mixamo_zombies_blender.py - the Mixamo zombie clips (Adobe licence: kept in the git-ignored
Assets/ThirdParty/Mixamo) turned into clean Unreal imports for the Husks / Rogue Operator.

In:   Assets/ThirdParty/Mixamo/Not So Scary Zombie Pack/*.fbx   (Mixamo "Without Skin" downloads, 30 fps)
Out:  Assets/ThirdParty/Mixamo/Processed/
        SK_AH_ZombieRig.fbx        the Mixamo skeleton with a stand-in mesh (one small box per bone, so Unreal
                                   keeps every bone) - the retarget source for the MetaHumans
        A_Zombie_<Name>.fbx        one clip each, on the same armature (same bone names, same rest pose)
        zombie_clips.json          what each clip is for, length, loop flag (Tools/import_mixamo_zombies_ue59.py
                                   reads it)
- locomotion clips (walk, run) and the stumble-and-fall death are made IN PLACE: the hips' horizontal drift
  (a straight line from the first to the last frame) is taken out, so the AI capsule drives the body
- "Lying" is a held frame 1 of the stand-up (the dormant pose of the husk lying in the flooded sump)
- the script checks itself: every clip is re-imported and its bone positions compared with the source

Run:  python3 Tools/prepare_mixamo_zombies_blender.py      (pip bpy)   or   blender -b -P <this>
"""

import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector


def _root():
    for a in sys.argv:
        if a.endswith("prepare_mixamo_zombies_blender.py") and os.path.isfile(a):
            return os.path.dirname(os.path.dirname(os.path.abspath(a)))
    try:
        return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    except NameError:
        return os.getcwd()


ROOT = _root()
SRC = os.environ.get("AH_MIXAMO_SRC", os.path.join(ROOT, "Assets", "ThirdParty", "Mixamo", "Not So Scary Zombie Pack"))
OUT = os.environ.get("AH_MIXAMO_OUT", os.path.join(ROOT, "Assets", "ThirdParty", "Mixamo", "Processed"))

# name, source file, role (the MetaHuman manifest key), loop, in place, frames (None = all)
CLIPS = [
    ("Idle", "zombie idle.fbx", "idle", True, False, None),
    ("IdleScratch", "zombie scratch idle.fbx", "idle2", True, False, None),
    ("IdleStill", "zombie idle (4).fbx", "dormant", True, False, None),
    ("Agonizing", "zombie agonizing.fbx", "agonize", True, False, None),
    ("Walk", "walking (2).fbx", "walk", True, True, None),
    ("WalkShort", "walking.fbx", "walk2", True, True, None),
    ("Run", "zombie running.fbx", "run", True, True, None),
    ("Alert", "zombie transition.fbx", "wake", False, False, None),
    ("StandUp", "zombie stand up.fbx", "wake_lying", False, False, None),
    ("Lying", "zombie stand up.fbx", "dormant_lying", True, False, (1, 2)),
    ("Attack", "zombie attack.fbx", "attack", False, False, None),
    ("Punch", "zombie punching.fbx", "attack2", False, False, None),
    ("Headbutt", "zombie headbutt.fbx", "attack3", False, False, None),
    ("Hit", "zombie reaction hit.fbx", "hit", False, False, None),
    ("Death", "zombie stumbling.fbx", "death", False, True, None),
]
RIG_FROM = "zombie idle (4).fbx"


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = 30


def fcurves_of(act):
    """Every F-curve of an action (Blender 4.4+ layered actions keep them in channel bags)."""
    out = list(getattr(act, "fcurves", []) or [])
    for layer in getattr(act, "layers", []) or []:
        for strip in layer.strips:
            for bag in getattr(strip, "channelbags", []) or []:
                out += list(bag.fcurves)
    return out


def _probe(arm, names=("mixamorig:Hips", "mixamorig:Head", "mixamorig:LeftHand")):
    sc = bpy.context.scene
    out = []
    if arm.animation_data and arm.animation_data.action:
        a, b = arm.animation_data.action.frame_range
        frames = [int(a), int((a + b) // 2), int(b)]
    else:
        frames = [sc.frame_current]
    for f in frames:
        sc.frame_set(f)
        out += [(arm.matrix_world @ arm.pose.bones[n].head).copy() for n in names]
    return out


def import_fbx(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=False)
    new = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in new if o.type == "ARMATURE")
    # bake the importer's Y-up -> Z-up rotation and the 0.01 cm scale into the bones: Unreal drops the
    # "Armature" node's own transform, so anything left on the object would lay the character on its side
    # (rotation) or shrink it to 1/100 (scale) in Unreal. Pose locations are in bone space, so they scale too.
    s = arm.scale.x
    if any(abs(a) > 1e-4 for a in arm.rotation_euler) or abs(s - 1.0) > 1e-6:
        want = _probe(arm)
        bpy.ops.object.select_all(action="DESELECT")
        for o in new:
            o.select_set(True)
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
        if arm.animation_data and arm.animation_data.action and abs(s - 1.0) > 1e-6:
            for fc in fcurves_of(arm.animation_data.action):
                if fc.data_path.endswith(".location"):
                    for kp in fc.keyframe_points:
                        kp.co[1] *= s
                        kp.handle_left[1] *= s
                        kp.handle_right[1] *= s
                    fc.update()
        for pb in arm.pose.bones:
            pb.location = pb.location * s if not (arm.animation_data and arm.animation_data.action) else pb.location
        got = _probe(arm)
        err = max((g - w).length for g, w in zip(got, want))
        if err > 0.002:
            raise RuntimeError("baking the armature transform moved the bones by %.1f mm (%s)" % (err * 1000.0, path))
    return arm


def hips(arm):
    return arm.pose.bones["mixamorig:Hips"]


def frame_range(arm):
    act = arm.animation_data.action
    a, b = act.frame_range
    return int(round(a)), int(round(b))


def make_in_place(arm):
    """Take the hips' straight-line horizontal drift out (world space), keep the bob and the sway."""
    sc = bpy.context.scene
    f0, f1 = frame_range(arm)
    pb = hips(arm)
    sc.frame_set(f0)
    p0 = (arm.matrix_world @ pb.matrix).translation.copy()
    sc.frame_set(f1)
    p1 = (arm.matrix_world @ pb.matrix).translation.copy()
    drift = p1 - p0
    drift.z = 0.0
    mats = {}
    for f in range(f0, f1 + 1):
        sc.frame_set(f)
        t = (f - f0) / float(max(1, f1 - f0))
        m = (arm.matrix_world @ pb.matrix).copy()
        m.translation = m.translation - drift * t
        mats[f] = m
    inv = arm.matrix_world.inverted()
    for f in range(f0, f1 + 1):
        sc.frame_set(f)
        pb.matrix = inv @ mats[f]
        bpy.context.view_layer.update()
        pb.keyframe_insert("location", frame=f)
    return drift.length


def trim(arm, frames):
    act = arm.animation_data.action
    a, b = frames
    for fc in fcurves_of(act):
        for i in reversed(range(len(fc.keyframe_points))):
            x = fc.keyframe_points[i].co[0]
            if x < a - 0.01 or x > b + 0.01:
                fc.keyframe_points.remove(fc.keyframe_points[i], fast=True)
        fc.update()
    # a held pose: frame b = frame a
    sc = bpy.context.scene
    sc.frame_set(a)
    for pb in arm.pose.bones:
        pb.keyframe_insert("location", frame=b)
        pb.keyframe_insert("rotation_quaternion" if pb.rotation_mode == "QUATERNION" else "rotation_euler", frame=b)
    sc.frame_start, sc.frame_end = a, b


def export(objs, path, anim):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"},
                             add_leaf_bones=False, use_armature_deform_only=False, armature_nodetype="NULL",
                             bake_anim=anim, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0,
                             apply_unit_scale=True, global_scale=1.0, axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE")


def bone_boxes(arm):
    """A mesh with a small box on every bone, weighted 100 % to it (Unreal keeps every weighted bone)."""
    verts, faces, groups = [], [], []
    for b in arm.data.bones:
        h = arm.matrix_world @ b.head_local
        t = arm.matrix_world @ b.tail_local
        c = (h + t) * 0.5
        s = max(0.004, min(0.03, (t - h).length * 0.25))
        base = len(verts)
        for dx in (-s, s):
            for dy in (-s, s):
                for dz in (-s, s):
                    verts.append((c.x + dx, c.y + dy, c.z + dz))
        for q in ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)):
            faces.append(tuple(base + i for i in q))
        groups.append((b.name, list(range(base, base + 8))))
    me = bpy.data.meshes.new("SK_AH_ZombieRig_Mesh")
    me.from_pydata(verts, [], faces)
    me.update()
    ob = bpy.data.objects.new("SK_AH_ZombieRig", me)
    bpy.context.scene.collection.objects.link(ob)
    for name, idx in groups:
        vg = ob.vertex_groups.new(name=name)
        vg.add(idx, 1.0, "REPLACE")
    ob.parent = arm
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    return ob


def sample(arm, frames, names):
    sc = bpy.context.scene
    out = {}
    for f in frames:
        sc.frame_set(f)
        out[f] = {n: (arm.matrix_world @ arm.pose.bones[n].head) for n in names}
    return out


def combined(report):
    """SK_AH_ZombieRig_Anims.fbx: the rig + every clip as its own take (Unreal makes one AnimSequence per take,
    the way the Gaunt's rig came in) - the simplest import, and what the editor script uses first."""
    reset()
    arm = import_fbx(os.path.join(OUT, "SK_AH_ZombieRig.fbx"))
    for o in list(bpy.data.objects):
        if o.type == "MESH":
            bpy.data.objects.remove(o)
    mesh = bone_boxes(arm)
    takes = []
    for c in report["clips"]:
        before = set(bpy.data.objects)
        acts_before = set(bpy.data.actions)
        a2 = import_fbx(os.path.join(OUT, c["file"]))
        act = next((a for a in bpy.data.actions if a not in acts_before), None)
        for o in [o for o in bpy.data.objects if o not in before]:
            bpy.data.objects.remove(o)
        if act is None:
            continue
        act.name = "Zombie_" + c["name"]
        act.use_fake_user = True
        takes.append(act)
    if arm.animation_data is None:
        arm.animation_data_create()
    track_names = []
    for act in takes:                       # one NLA track per take: the exporter writes each as a take
        tr = arm.animation_data.nla_tracks.new()
        tr.name = act.name
        st = tr.strips.new(act.name, int(act.frame_range[0]), act)
        track_names.append(tr.name)
    arm.animation_data.action = None
    path = os.path.join(OUT, "SK_AH_ZombieRig_Anims.fbx")
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"},
                             add_leaf_bones=False, use_armature_deform_only=False, armature_nodetype="NULL",
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=True,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0,
                             apply_unit_scale=True, global_scale=1.0, axis_forward="-Y", axis_up="Z")
    # check: the takes come back
    reset()
    bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=False)
    names = sorted(a.name for a in bpy.data.actions)
    print("[Zombies] combined %s: %d takes back (%s)" % (os.path.basename(path), len(names), ", ".join(names)))
    report["combined"] = os.path.basename(path)


def main():
    os.makedirs(OUT, exist_ok=True)
    report = {"clips": [], "rig": "SK_AH_ZombieRig.fbx", "fps": 30}
    # ---- the rig
    reset()
    arm = import_fbx(os.path.join(SRC, RIG_FROM))
    if arm.animation_data:
        arm.animation_data.action = None
    for pb in arm.pose.bones:
        pb.location = (0, 0, 0)
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.rotation_euler = (0, 0, 0)
        pb.scale = (1, 1, 1)
    mesh = bone_boxes(arm)
    rig_path = os.path.join(OUT, "SK_AH_ZombieRig.fbx")
    export([arm, mesh], rig_path, anim=False)
    bones = [b.name for b in arm.data.bones]
    rest = {b.name: (arm.matrix_world @ b.head_local) for b in arm.data.bones}
    report["bones"] = len(bones)
    height = max(v.z for v in rest.values()) - min(v.z for v in rest.values())
    print("[Zombies] rig: %d bones, %.1f cm tall -> %s" % (len(bones), height * 100.0, rig_path))

    check = ["mixamorig:Hips", "mixamorig:Head", "mixamorig:LeftHand", "mixamorig:RightFoot", "mixamorig:RightHandIndex3"]
    worst_all = 0.0
    for name, src, role, loop, in_place, frames in CLIPS:
        path = os.path.join(SRC, src)
        if not os.path.isfile(path):
            print("[Zombies] missing %s - skipped" % src)
            continue
        reset()
        arm = import_fbx(path)
        drift = 0.0
        if frames:
            trim(arm, frames)
        if in_place:
            drift = make_in_place(arm)
        f0, f1 = frame_range(arm) if not frames else frames
        bpy.context.scene.frame_start, bpy.context.scene.frame_end = f0, f1
        ref = sample(arm, sorted(set([f0, (f0 + f1) // 2, f1])), check)
        out = os.path.join(OUT, "A_Zombie_%s.fbx" % name)
        # the stand-in mesh goes along: with a skin the file carries a bind pose, so the re-imported rest pose
        # is the T-pose (without one the FBX rest would be whatever frame was current at export)
        bpy.context.scene.frame_set(f0)
        export([arm, bone_boxes(arm)], out, anim=True)
        # ---- self-check: same bones, same rest pose, same motion after the round trip
        reset()
        arm2 = import_fbx(out)
        names2 = [b.name for b in arm2.data.bones]
        if names2 != bones:
            print("[Zombies] FAIL %s: bone list differs from the rig" % name)
        rest2 = {b.name: (arm2.matrix_world @ b.head_local) for b in arm2.data.bones}
        rest_err = max((rest2[n] - rest[n]).length for n in bones if n in rest2)
        g0, g1 = frame_range(arm2)
        off = g0 - f0                     # the importer may start the clip a frame later
        got = sample(arm2, [f + off for f in sorted(ref.keys())], check)
        err = max((got[f + off][n] - ref[f][n]).length for f in ref for n in check)
        worst_all = max(worst_all, err, rest_err)
        secs = (f1 - f0) / 30.0
        report["clips"].append({"name": name, "file": os.path.basename(out), "role": role, "loop": loop,
                                "in_place": in_place, "frames": [f0, f1], "seconds": round(secs, 3),
                                "removed_drift_cm": round(drift * 100.0, 1)})
        print("[Zombies] %-12s %-14s %5.2f s  frames %d-%d (re-import %d-%d)  drift removed %5.1f cm  "
              "round-trip error %.2f mm, rest %.2f mm" % (name, role, secs, f0, f1, g0, g1, drift * 100.0,
                                                          err * 1000.0, rest_err * 1000.0))
    combined(report)
    with open(os.path.join(OUT, "zombie_clips.json"), "w") as f:
        json.dump(report, f, indent=1)
    print("[Zombies] %d clips, worst round-trip error %.2f mm -> %s" % (len(report["clips"]), worst_all * 1000.0, OUT))


main()
