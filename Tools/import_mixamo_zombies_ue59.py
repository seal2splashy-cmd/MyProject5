"""
import_mixamo_zombies_ue59.py - run INSIDE the Unreal Editor 5.9 (`py Tools/import_mixamo_zombies_ue59.py`).

The Mixamo zombie clips (Tools/prepare_mixamo_zombies_blender.py -> Assets/ThirdParty/Mixamo/Processed, git-ignored:
Adobe licence) onto the Husk / Rogue Operator MetaHumans:

  1. imports SK_AH_ZombieRig_Anims.fbx (the Mixamo skeleton + a stand-in mesh + 15 takes) ->
       /Game/AnomalyHunter/Characters/Zombie/SK_AH_ZombieRig, SKEL_AH_ZombieRig,
       /Game/AnomalyHunter/Characters/Zombie/Mixamo/A_Zombie_<Name>                ** SAVED **
  2. IK rigs for both skeletons (auto-generated retarget chains: spine, neck, head, arms, legs, fingers) and an
     IK Retargeter Mixamo -> MetaHuman (auto-mapped chains, auto-aligned retarget pose)                ** SAVED **
       /Game/AnomalyHunter/Characters/Zombie/Retarget/IK_AH_Mixamo, IK_AH_MetaHuman, RTG_AH_Mixamo_to_MetaHuman
  3. batch-retargets every clip onto the Husk body -> /Game/AnomalyHunter/Characters/Zombie/MetaHuman/
     A_Husk_<Name> (the Rogue Operator shares the MetaHuman body skeleton)                            ** SAVED **
  4. writes the clips into Config/AHMetaHumans.json ("anims" of the Husk + RogueOperator profiles: idle, walk,
     run, attack, attack2, attack3, hit, death, dormant, dormant_lying, wake, wake_lying + the clips' ground
     speeds walk_cm_s / run_cm_s / run_above_cm_s) - the bodies pick them up at the next PIE

Also writes Saved/dev/zombie_import_report.json (what worked, what each API offered) - the retarget API moves
between engine versions, so every step is tried and logged rather than assumed. Re-runnable: replaces the clips.
"""

import json
import os
import traceback

import unreal

TAG = "[Zombies]"
ROOT_DIR = "/Game/AnomalyHunter/Characters/Zombie"
MIXAMO_DIR = ROOT_DIR + "/Mixamo"
RTG_DIR = ROOT_DIR + "/Retarget"
OUT_DIR = ROOT_DIR + "/MetaHuman"
TMP_DIR = ROOT_DIR + "/_Import"
TARGET_BODY = "/Game/AnomalyHunter/Characters/MetaHumans/Unpacked/AH_Husk/Body/SKM_MHC_AH_Husk_BodyMesh"
PROFILES = ("Husk", "RogueOperator")

eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
REPORT = {"steps": [], "api": {}}


def project_dir():
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


PROCESSED = os.path.join(project_dir(), "Assets", "ThirdParty", "Mixamo", "Processed")


def log(msg):
    unreal.log("%s %s" % (TAG, msg))
    REPORT["steps"].append(msg)


def warn(msg):
    unreal.log_warning("%s %s" % (TAG, msg))
    REPORT["steps"].append("WARN " + msg)


def try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception:
        return False


def folder(path):
    if not eal.does_directory_exist(path):
        eal.make_directory(path)


def assets_in(path, cls, recursive=True):
    out = []
    for p in eal.list_assets(path, recursive=recursive, include_folder=False):
        obj = eal.load_asset(p)
        if isinstance(obj, cls):
            out.append(obj)
    return out


def move_to(obj, dest):
    src = obj.get_path_name().split(".")[0]
    if src == dest:
        return obj
    if eal.does_asset_exist(dest):
        eal.delete_asset(dest)
    eal.rename_asset(src, dest)
    return eal.load_asset(dest)


def methods(obj_or_cls):
    try:
        return sorted(m for m in dir(obj_or_cls) if not m.startswith("_"))
    except Exception:
        return []


# ============================================================================ 1. import
def import_clips():
    clips_json = os.path.join(PROCESSED, "zombie_clips.json")
    fbx = os.path.join(PROCESSED, "SK_AH_ZombieRig_Anims.fbx")
    if not os.path.isfile(fbx):
        unreal.log_error("%s %s is missing - run Tools/prepare_mixamo_zombies_blender.py first" % (TAG, fbx))
        return None, None
    meta = json.load(open(clips_json)) if os.path.isfile(clips_json) else {"clips": []}
    folder(ROOT_DIR)
    folder(MIXAMO_DIR)
    if eal.does_directory_exist(TMP_DIR):
        eal.delete_directory(TMP_DIR)
    folder(TMP_DIR)
    opts = unreal.FbxImportUI()
    try_set(opts, "import_mesh", True)
    try_set(opts, "import_as_skeletal", True)
    try_set(opts, "mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    try_set(opts, "import_animations", True)
    try_set(opts, "import_materials", False)
    try_set(opts, "import_textures", False)
    try_set(opts, "create_physics_asset", False)
    try:
        ad = opts.get_editor_property("anim_sequence_import_data")
        try_set(ad, "import_bone_tracks", True)
        try_set(ad, "remove_redundant_keys", False)
        try_set(ad, "use_default_sample_rate", False)
        try_set(ad, "custom_sample_rate", 30)
    except Exception:
        pass
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx)
    task.set_editor_property("destination_path", TMP_DIR)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", opts)
    asset_tools.import_asset_tasks([task])

    meshes = assets_in(TMP_DIR, unreal.SkeletalMesh)
    if not meshes:
        unreal.log_error("%s the FBX imported but no skeletal mesh turned up in %s" % (TAG, TMP_DIR))
        return None, None
    # skeleton first (the mesh + clips reference it; rename_asset fixes the references)
    skels = assets_in(TMP_DIR, unreal.Skeleton)
    if skels:
        move_to(skels[0], ROOT_DIR + "/SKEL_AH_ZombieRig")
    mesh = move_to(meshes[0], ROOT_DIR + "/SK_AH_ZombieRig")
    names = {c["name"]: c for c in meta.get("clips", [])}
    got = []
    for anim in assets_in(TMP_DIR, unreal.AnimSequence):
        n = anim.get_name()
        key = n.split("Zombie_")[-1] if "Zombie_" in n else n
        key = key.split("_")[0] if key not in names else key
        for cand in sorted(names, key=len, reverse=True):
            if n.endswith(cand) or ("Zombie_" + cand) in n:
                key = cand
                break
        try_set(anim, "enable_root_motion", False)
        a = move_to(anim, MIXAMO_DIR + "/A_Zombie_" + key)
        got.append(key)
    for p in eal.list_assets(TMP_DIR, recursive=True, include_folder=False):
        eal.delete_asset(p.split(".")[0])
    eal.delete_directory(TMP_DIR)
    for p in eal.list_assets(ROOT_DIR, recursive=True, include_folder=False):
        eal.save_asset(p.split(".")[0], only_if_is_dirty=True)
    log("imported %s + %d clips: %s" % (mesh.get_path_name(), len(got), ", ".join(sorted(got))))
    REPORT["clips_imported"] = sorted(got)
    return mesh, meta


# ============================================================================ 2. IK rigs + retargeter
def new_asset(name, path, cls, factory):
    full = path + "/" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    return asset_tools.create_asset(name, path, cls, factory)


def bone_names(mesh):
    try:
        skel = mesh.get_editor_property("skeleton")
        ref = unreal.SkeletalMeshEditorSubsystem if False else None
    except Exception:
        skel = None
    names = []
    for getter in (lambda: [str(n) for n in unreal.EditorSkeletalMeshLibrary.get_bone_names(mesh)] if hasattr(unreal, "EditorSkeletalMeshLibrary") and hasattr(unreal.EditorSkeletalMeshLibrary, "get_bone_names") else None,
                   lambda: [str(n) for n in unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_bone_names(mesh)],
                   lambda: [str(n) for n in mesh.get_editor_property("skeleton").get_editor_property("bone_tree")]):
        try:
            r = getter()
            if r:
                return r
        except Exception:
            continue
    return names


def make_ik_rig(name, mesh, root_hint=None):
    rig = new_asset(name, RTG_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    REPORT["api"]["IKRigController"] = methods(ctrl)
    ctrl.set_skeletal_mesh(mesh)
    done = False
    for fn in ("apply_auto_generated_retarget_definition", "apply_auto_fbik"):
        if hasattr(ctrl, fn) and fn.startswith("apply_auto_generated"):
            try:
                getattr(ctrl, fn)()
                done = True
                log("%s: auto retarget definition (%d chains)" % (name, len(ctrl.get_retarget_chains())))
            except Exception as exc:
                warn("%s: %s failed: %s" % (name, fn, exc))
    if not done:
        warn("%s: no auto retarget definition in this engine - chains must be added by hand" % name)
    # the hips carry the height: retarget root = the pelvis / Hips bone, never the skeleton's root bone (with
    # the root as retarget root the MetaHuman's hip height went into its root bone and the body sank to the waist)
    if root_hint:
        names = bone_names(mesh)
        pick = next((n for n in names if n.lower() == root_hint.lower()), None) or \
            next((n for n in names if n.lower().endswith(root_hint.lower())), None) or root_hint
        try:
            ctrl.set_retarget_root(unreal.Name(pick))
        except Exception as exc:
            warn("%s: set_retarget_root(%s) failed: %s" % (name, pick, exc))
    try:
        log("%s: retarget root %s" % (name, ctrl.get_retarget_root()))
    except Exception:
        pass
    eal.save_loaded_asset(rig)
    return rig


def make_retargeter(src_rig, dst_rig, src_mesh, dst_mesh):
    rtg = new_asset("RTG_AH_Mixamo_to_MetaHuman", RTG_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
    ctrl = unreal.IKRetargeterController.get_controller(rtg)
    REPORT["api"]["IKRetargeterController"] = methods(ctrl)
    side = getattr(unreal, "RetargetSourceOrTarget", None)
    ok = False
    for attempt in (lambda: (ctrl.set_ik_rig(side.SOURCE, src_rig), ctrl.set_ik_rig(side.TARGET, dst_rig)),
                    lambda: (ctrl.set_source_ik_rig(src_rig), ctrl.set_target_ik_rig(dst_rig))):
        try:
            attempt()
            ok = True
            break
        except Exception as exc:
            REPORT["steps"].append("set rigs attempt failed: %s" % exc)
    if not ok:
        warn("couldn't set the retargeter's IK rigs")
    for attempt in (lambda: (ctrl.set_preview_mesh(side.SOURCE, src_mesh), ctrl.set_preview_mesh(side.TARGET, dst_mesh)),):
        try:
            attempt()
        except Exception as exc:
            REPORT["steps"].append("preview mesh: %s" % exc)
    # 5.6+: the op stack (pelvis motion, FK chains, IK, ...) must exist before chains map into it
    for fn in ("add_default_ops",):
        if hasattr(ctrl, fn):
            try:
                getattr(ctrl, fn)()
                log("retargeter: %s" % fn)
            except Exception as exc:
                warn("retargeter %s: %s" % (fn, exc))
    # the Root Motion op copies the pelvis height into the root bone and leaves the pelvis ~14 cm under it; the
    # MetaHuman bodies play the clips with the root at its reference pose (no root motion), so that op would
    # sink them to the waist: turn it off and the pelvis keeps its own height
    try:
        n_ops = ctrl.get_num_retarget_ops()
        names = []
        for i in range(n_ops):
            try:
                nm = str(ctrl.get_op_name(i))
            except Exception:
                nm = "op%d" % i
            names.append(nm)
            if "root" in nm.lower() and "motion" in nm.lower():
                done = False
                for args in ((unreal.Name(nm), False), (i, False), (nm, False)):
                    try:
                        ctrl.set_retarget_op_enabled(*args)
                        done = True
                        break
                    except Exception:
                        continue
                log("retargeter: %s %s" % (nm, "disabled" if done else "could NOT be disabled"))
        log("retargeter ops: %s" % ", ".join(names))
        REPORT["ops"] = names
    except Exception as exc:
        warn("retargeter ops: %s" % exc)
    try:
        fuzzy = unreal.AutoMapChainType.FUZZY
    except Exception:
        fuzzy = None
    for attempt in (lambda: ctrl.auto_map_chains(fuzzy, True), lambda: ctrl.auto_map_chains(fuzzy)):
        try:
            attempt()
            log("retargeter: chains auto-mapped")
            break
        except Exception as exc:
            REPORT["steps"].append("auto_map_chains: %s" % exc)
    # retarget pose: line the source's T-pose up with the MetaHuman's A-pose
    for fn, args in (("auto_align_all_bones", (side.SOURCE if side else None,)),
                     ("auto_align_all_bones", (side.TARGET if side else None,))):
        if hasattr(ctrl, fn):
            try:
                getattr(ctrl, fn)(*args)
                log("retargeter: %s%s" % (fn, args))
            except Exception as exc:
                REPORT["steps"].append("%s: %s" % (fn, exc))
    eal.save_loaded_asset(rtg)
    return rtg


def retarget_all(rtg, src_mesh, dst_mesh):
    folder(OUT_DIR)
    clips = assets_in(MIXAMO_DIR, unreal.AnimSequence)
    REPORT["api"]["IKRetargetBatchOperation"] = methods(unreal.IKRetargetBatchOperation)
    datas = [unreal.AssetData(c.get_path_name()) if hasattr(unreal, "AssetData") else c for c in clips]
    try:
        datas = [unreal.EditorAssetLibrary.find_asset_data(c.get_path_name()) for c in clips]
    except Exception:
        pass
    made = None
    for attempt in (lambda: unreal.IKRetargetBatchOperation.duplicate_and_retarget(
                        datas, src_mesh, dst_mesh, rtg, "", "", "A_Husk_", "", False, True, True),
                    lambda: unreal.IKRetargetBatchOperation.duplicate_and_retarget(
                        datas, src_mesh, dst_mesh, rtg, "", "", "A_Husk_", "")):
        try:
            made = attempt()
            break
        except Exception as exc:
            REPORT["steps"].append("duplicate_and_retarget: %s" % exc)
    if made is None:
        warn("batch retarget failed (see Saved/dev/zombie_import_report.json)")
        return {}
    out = {}
    for d in made:
        p = str(d.package_name) if hasattr(d, "package_name") else str(d)
        a = eal.load_asset(p)
        if not isinstance(a, unreal.AnimSequence):
            continue
        name = a.get_name()
        key = name.replace("A_Husk_A_Zombie_", "").replace("A_Husk_", "").replace("A_Zombie_", "")
        dest = OUT_DIR + "/A_Husk_" + key
        a = move_to(a, dest)
        try_set(a, "enable_root_motion", False)
        eal.save_loaded_asset(a)
        out[key] = a.get_path_name()
    log("retargeted %d clips onto %s -> %s" % (len(out), dst_mesh.get_name(), OUT_DIR))
    try:
        a = eal.load_asset(out.get("IdleStill") or list(out.values())[0])
        for bn in ("root", "pelvis"):
            t = unreal.AnimationLibrary.get_bone_pose_for_time(a, bn, 0.0, False)
            log("check %s %s at t0: loc %s rot %s" % (a.get_name(), bn, t.translation, t.rotation.rotator()))
    except Exception as exc:
        warn("pose check: %s" % exc)
    return out


# ============================================================================ 4. manifest
ROLE_OF = {"Idle": "idle", "IdleScratch": "idle2", "IdleStill": "dormant", "Agonizing": "agonize", "Walk": "walk",
           "WalkShort": "walk2", "Run": "run", "Alert": "wake", "StandUp": "wake_lying", "Lying": "dormant_lying",
           "Attack": "attack", "Punch": "attack2", "Headbutt": "attack3", "Hit": "hit", "Death": "death"}


def clip_speeds(meta):
    """Ground speed each in-place locomotion clip was captured at (the drift taken out / its length)."""
    out = {}
    for c in (meta or {}).get("clips", []):
        if c.get("in_place") and c.get("seconds"):
            out[c["name"]] = c.get("removed_drift_cm", 0.0) / max(0.1, c["seconds"])
    return out


def write_manifest(paths, meta=None):
    p = os.path.join(project_dir(), "Config", "AHMetaHumans.json")
    if not os.path.isfile(p):
        warn("no Config/AHMetaHumans.json (run Tools/create_operator_metahuman_ue59.py / the MetaHuman setup first)")
        return
    data = json.load(open(p))
    profiles = data.get("profiles", data)
    n = 0
    for name in PROFILES:
        prof = profiles.get(name) if isinstance(profiles, dict) else None
        if prof is None:
            continue
        anims = prof.setdefault("anims", {})
        for key, path in paths.items():
            role = ROLE_OF.get(key)
            if role:
                anims[role] = path
                n += 1
        sp = clip_speeds(meta)
        if sp.get("Walk"):
            anims["walk_cm_s"] = round(sp["Walk"], 1)
        if sp.get("Run"):
            anims["run_cm_s"] = round(sp["Run"], 1)
        anims["run_above_cm_s"] = 110.0          # the shuffle looks wrong much faster than this: run instead
    with open(p, "w") as f:
        json.dump(data, f, indent=2)
    log("Config/AHMetaHumans.json: %d clip slots filled for %s" % (n, ", ".join(PROFILES)))


def main():
    try:
        if "--retarget-only" in getattr(__import__("sys"), "argv", []):
            src_mesh = eal.load_asset(ROOT_DIR + "/SK_AH_ZombieRig")
            cj = os.path.join(PROCESSED, "zombie_clips.json")
            meta = json.load(open(cj)) if os.path.isfile(cj) else {"clips": []}
        else:
            src_mesh, meta = import_clips()
        if src_mesh is None:
            return
        dst_mesh = eal.load_asset(TARGET_BODY)
        if dst_mesh is None:
            unreal.log_error("%s no MetaHuman body at %s" % (TAG, TARGET_BODY))
            return
        try:
            REPORT["target_skeleton"] = dst_mesh.get_editor_property("skeleton").get_path_name()
        except Exception:
            pass
        folder(RTG_DIR)
        src_rig = make_ik_rig("IK_AH_Mixamo", src_mesh, "Hips")
        dst_rig = make_ik_rig("IK_AH_MetaHuman", dst_mesh, "pelvis")
        rtg = make_retargeter(src_rig, dst_rig, src_mesh, dst_mesh)
        paths = retarget_all(rtg, src_mesh, dst_mesh)
        if paths:
            write_manifest(paths, meta)
    except Exception:
        REPORT["exception"] = traceback.format_exc()
        unreal.log_error("%s %s" % (TAG, traceback.format_exc()))
    finally:
        out = os.path.join(project_dir(), "Saved", "dev", "zombie_import_report.json")
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "w") as f:
            json.dump(REPORT, f, indent=1)
        unreal.log("%s report -> %s" % (TAG, out))


main()
