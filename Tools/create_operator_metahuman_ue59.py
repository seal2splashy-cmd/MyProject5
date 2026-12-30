"""
create_operator_metahuman_ue59.py - run INSIDE the Unreal Editor 5.9 (Tools > Execute Python Script...).
Needs the "MetaHuman Creator" plugin (MetaHumanCharacter) enabled and the editor signed in to an Epic account
(auto-rigging and high-res textures are MetaHuman Cloud services; the first request opens the sign-in).

Makes the game's MetaHumans and tells the C++ where they are:

  Operator       the player (first-person arms/hands)       adult male, fit, tactical clothing
  Husk           infected facility staff (AEnemy)            pale, gaunt, scrubs/coveralls, blood overlay
  RogueOperator  rogue security (ASmartEnemy)                adult male, heavier build, tactical kit

For each profile, as far as 5.9's Python API allows (every step is optional and logged, nothing aborts):
  1. creates/loads the MetaHuman Character asset  /Game/AnomalyHunter/Characters/MetaHumans/MHC_AH_<Name>
  2. body: sets the parametric body constraints (height, chest, waist...) that exist by those names
  3. wardrobe: adds the first wardrobe items whose names match the profile's keywords (see MODE = "list")
  4. auto-rig (joints only - enough for a game) and downloads the high-res textures (blocking)
  5. assembles with the UE Optimized pipeline, High quality, into /Game/MetaHumans/AH_<Name>
  6. manifest: reads each assembled BP_AH_<Name> (body / face / clothing meshes, grooms + bindings) and
     writes Config/AHMetaHumans.json, which UOperatorArmsComponent and UAHMetaHumanBodyComponent read
  7. marks the UE5 Mannequin skeleton (Third Person template) compatible with the MetaHuman body skeleton so
     the enemies can play its idle/walk/jog clips, and records those clips in the manifest

What the API can't do well (skin tone, face sculpting, exact outfit choice) is a short click-list in
Docs/METAHUMAN_CHARACTERS.md - make the character by hand, assemble it to /Game/MetaHumans/AH_<Name>
(or put its BP path in MANUAL_BLUEPRINTS below) and run this script with MODE = "manifest".

MODE (edit below, or set the environment variable AH_MH_MODE before starting the editor):
  "list"      log wardrobe items, body constraint names and skin settings fields - change nothing
  "all"       steps 1-7 (default)
  "build"     steps 1-5 only
  "manifest"  steps 6-7 only (fast; run after assembling by hand or after any change)

Saves: the MetaHuman Character assets it creates, the assembled assets (the build does), and the two
skeletons it marks compatible. Never touches levels. Log prefix [AHMetaHuman].
"""

import json
import os

import unreal

MODE = os.environ.get("AH_MH_MODE", "all").strip().lower()

CHAR_DIR = "/Game/AnomalyHunter/Characters/MetaHumans"
MAT_DIR = "/Game/AnomalyHunter/Characters/Materials"
ASSEMBLY_ROOT = "/Game/MetaHumans"

# If you made / assembled a MetaHuman by hand under another name, map it here, e.g.
#   "Operator": "/Game/MetaHumans/Jeff/BP_Jeff",
MANUAL_BLUEPRINTS = {
}

PROFILES = {
    "Operator": {
        "build_name": "AH_Operator",
        # parametric body targets (cm), applied to constraints whose name contains the key
        # "heavy soldier": thick-armed operator who lifts - ~42 cm arms, near the top of the creator's
        # muscularity range, a little body fat so it reads as real strength, not stage-lean
        # (cm; muscularity/fat are the creator's parametric sliders)
        # (Dec 23: "thicker bulkier forearms like a lot more") -> powerlifter forearms
        "body": {"height": 181.0, "chest": 118.0, "waist": 90.0, "bicep": 46.0, "forearm": 41.0,
                 "wrist": 20.5, "hand_circumference": 24.0, "muscularity": 2.32, "fat": -0.2},
        # olive / Mediterranean, sun-weathered: tone UV on the creator's chart, older body texture
        # (more creases), rougher less dewy skin, sun spots via freckles, no undershirt
        "skin": {"u": 0.46, "v": 0.62, "body_texture_index": 5, "roughness": 1.12,
                 "show_top_underwear": False,
                 "freckles": {"density": 0.6, "strength": 0.32, "saturation": 0.5, "tone_shift": 0.7}},
        # wardrobe keywords in priority order (first match per group wins)
        "wardrobe": [["tactical", "military", "combat", "utility", "cargo", "techwear", "jacket", "hoodie"],
                     ["pants", "trousers", "cargo"],
                     ["boot", "shoe"]],
        "hair": ["buzz", "short", "crew", "fade"],
        # "" = the MetaHuman's own scanned skin on the FP hands/arms (looks far more real than a flat glove
        # material over the whole body); put MAT_DIR + "/MI_AH_TacticalGlove.MI_AH_TacticalGlove" back for gloves
        "body_material_override": "",
        "overlay_material": "",
    },
    "Husk": {
        "build_name": "AH_Husk",
        "body": {"height": 176.0, "chest": 90.0, "waist": 74.0, "hips": 90.0},
        "wardrobe": [["scrub", "medical", "coverall", "overall", "jumpsuit", "uniform", "shirt", "tshirt", "t-shirt"],
                     ["pants", "trousers"],
                     ["shoe", "sneaker", "boot"]],
        "hair": ["bald", "buzz", "short"],
        "body_material_override": "",
        "overlay_material": MAT_DIR + "/MI_AH_BloodGrime.MI_AH_BloodGrime",
    },
    "RogueOperator": {
        "build_name": "AH_RogueOperator",
        "body": {"height": 185.0, "chest": 110.0, "waist": 90.0, "hips": 102.0},
        "wardrobe": [["tactical", "military", "combat", "security", "techwear", "jacket", "vest"],
                     ["pants", "trousers", "cargo"],
                     ["boot", "shoe"]],
        "hair": ["buzz", "short", "crew"],
        "body_material_override": "",
        "overlay_material": "",
    },
}

# UE5 Mannequin clips (Content Browser > Add > Add Feature or Content Pack > Third Person) - first found wins
ANIM_CANDIDATES = {
    "idle": ["/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle"],
    "walk": ["/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd",
             "/Game/Characters/Mannequins/Anims/Unarmed/Walk/MM_Walk_Fwd"],
    "run": ["/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_Fwd",
            "/Game/Characters/Mannequins/Anims/Unarmed/MM_Run_Fwd"],
}
MANNEQUIN_SKELETONS = ["/Game/Characters/Mannequins/Meshes/SK_Mannequin"]

eal = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[AHMetaHuman] " + str(msg))


def warn(msg):
    unreal.log_warning("[AHMetaHuman] " + str(msg))


def load(path):
    if not path:
        return None
    pkg = path.split(".")[0]
    return eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None


def object_path(obj):
    try:
        return obj.get_path_name()
    except Exception:
        return ""


def prop(obj, *names):
    for name in names:
        try:
            return obj.get_editor_property(name)
        except Exception:
            continue
    return None


def registry():
    return unreal.AssetRegistryHelpers.get_asset_registry()


def assets_of_class(module, cls, paths=("/Game",)):
    out = []
    try:
        flt = unreal.ARFilter(class_paths=[unreal.TopLevelAssetPath(module, cls)],
                              package_paths=list(paths), recursive_paths=True, recursive_classes=True)
        out = list(registry().get_assets(flt))
    except Exception as exc:
        warn("asset search for %s.%s failed: %s" % (module, cls, exc))
    return out


def subsystem():
    cls = getattr(unreal, "MetaHumanCharacterEditorSubsystem", None)
    if cls is None:
        warn("MetaHumanCharacterEditorSubsystem isn't available - enable the MetaHuman Creator plugin "
             "(Edit > Plugins > 'MetaHuman Creator'), restart, run again.")
        return None
    return unreal.get_editor_subsystem(cls)


# ----------------------------------------------------------------------------- 1. character asset
def create_or_load_character(name):
    asset_name = "MHC_AH_" + name
    path = CHAR_DIR + "/" + asset_name
    if eal.does_asset_exist(path):
        log("%s: using existing %s" % (name, path))
        return eal.load_asset(path)
    if not eal.does_directory_exist(CHAR_DIR):
        eal.make_directory(CHAR_DIR)
    factory_cls = getattr(unreal, "MetaHumanCharacterFactoryNew", None)
    char_cls = getattr(unreal, "MetaHumanCharacter", None)
    if not factory_cls or not char_cls:
        warn("MetaHuman Character classes missing - is the plugin enabled?")
        return None
    try:
        ch = asset_tools.create_asset(asset_name, CHAR_DIR, char_cls, factory_cls())
    except Exception as exc:
        warn("%s: create_asset failed (%s). Create it by hand: Content Browser > right-click > MetaHuman > "
             "MetaHuman Character, name it %s in %s." % (name, exc, asset_name, CHAR_DIR))
        return None
    if ch:
        eal.save_loaded_asset(ch)
        log("%s: created %s" % (name, path))
    return ch


def open_for_edit(sub, ch):
    try:
        if sub.is_object_added_for_editing(ch):
            return True
        if sub.try_add_object_to_edit(ch):
            return True
    except Exception as exc:
        warn("try_add_object_to_edit failed: %s" % exc)
    warn("%s is open in the MetaHuman Creator editor (or can't be edited) - close that tab and re-run."
         % ch.get_name())
    return False


# ----------------------------------------------------------------------------- 2. body
def set_body(sub, ch, targets):
    try:
        constraints = sub.get_body_constraints(ch)
    except Exception as exc:
        warn("get_body_constraints failed: %s" % exc)
        return
    changed = []
    for c in constraints:
        # start clean: only the constraints we set below stay active (a re-run undoes old bad matches)
        try:
            c.set_editor_property("is_active", False)
        except Exception:
            pass
        cname = str(prop(c, "name")).lower().replace(" ", "_")
        for key, value in targets.items():
            # exact name match first-class; a substring only if it's the whole word (height must not
            # hit shoulder_height / neck_to_waist must not hit waist)
            if cname == key or cname in (key + "_circumference", key + "_girth", "body_" + key):
                lo, hi = prop(c, "min_measurement"), prop(c, "max_measurement")
                v = float(value)
                if lo is not None and hi is not None and hi > lo:
                    v = max(float(lo), min(float(hi), v))
                try:
                    c.set_editor_property("is_active", True)
                    c.set_editor_property("target_measurement", v)
                    changed.append("%s=%.0f" % (cname, v))
                except Exception as exc:
                    warn("can't set %s: %s" % (cname, exc))
                break
    if not changed:
        log("no body constraints matched %s (names: %s)" % (list(targets),
            [str(prop(c, "name")) for c in constraints]))
        return
    try:
        sub.set_body_constraints(ch, constraints)
        sub.commit_body_state(ch)
        log("body: " + ", ".join(changed))
    except Exception as exc:
        warn("set/commit body failed: %s" % exc)


# ----------------------------------------------------------------------------- 2b. skin
def set_skin(sub, ch, cfg):
    want = cfg.get("skin")
    if not want:
        return
    try:
        settings = ch.get_editor_property("skin_settings")
        skin = settings.get_editor_property("skin")
        for key in ("u", "v", "body_texture_index", "face_texture_index", "roughness", "show_top_underwear",
                    "palm_lightness"):
            if key in want:
                skin.set_editor_property(key, want[key])
        settings.set_editor_property("skin", skin)
        if "freckles" in want:
            fr = settings.get_editor_property("freckles")
            for key, value in want["freckles"].items():
                fr.set_editor_property(key, value)
            settings.set_editor_property("freckles", fr)
        sub.commit_skin_settings(ch, settings)
        log("skin: " + ", ".join("%s=%s" % kv for kv in sorted(want.items())))
    except Exception as exc:
        warn("skin settings failed: %s" % exc)


# ----------------------------------------------------------------------------- 3. wardrobe
def wardrobe_items():
    items = []
    for module, cls in (("/Script/MetaHumanCharacterPalette", "MetaHumanWardrobeItem"),):
        for data in assets_of_class(module, cls, ("/Game", "/MetaHumanCharacter", "/MetaHuman")):
            items.append((str(data.asset_name), str(data.package_name)))
    return sorted(set(items))


def guess_slot(item_name, item):
    explicit = prop(item, "slot_name")
    if explicit and str(explicit) != "None":
        return str(explicit)
    low = item_name.lower()
    for key, slot in (("eyebrow", "Eyebrows"), ("eyelash", "Eyelashes"), ("beard", "Beard"),
                      ("mustache", "Mustache"), ("moustache", "Mustache"), ("fuzz", "PeachFuzz"), ("hair", "Hair")):
        if key in low:
            return slot
    return "Outfits"


def add_wardrobe_item(ch, package, item_name):
    item = load(package)
    if not item:
        return False
    coll = prop(ch, "internal_collection")
    if not coll:
        warn("character has no internal_collection")
        return False
    slot = guess_slot(item_name, item)
    try:
        result = coll.try_add_item_from_wardrobe_item(slot, item)
    except Exception as exc:
        warn("try_add_item_from_wardrobe_item(%s, %s) failed: %s" % (slot, item_name, exc))
        return False
    key, ok = None, True
    if isinstance(result, tuple):
        ok = bool(result[0])
        key = result[1] if len(result) > 1 else None
    elif isinstance(result, bool):
        ok = result
    else:
        key = result
    if not ok or key is None:
        warn("couldn't add %s to slot %s" % (item_name, slot))
        return False
    try:
        sel = unreal.MetaHumanPipelineSlotSelection()
        sel.set_editor_property("slot_name", slot)
        sel.set_editor_property("selected_item", key)
        inst = prop(coll, "default_instance")
        added = inst.try_add_slot_selection(sel) if inst else False
        log("wardrobe: %s -> %s%s" % (item_name, slot, "" if added else " (added to the palette, not selected)"))
        return True
    except Exception as exc:
        warn("slot selection for %s failed: %s" % (item_name, exc))
        return False


def dress(sub, ch, cfg, items):
    used = set()
    groups = list(cfg.get("wardrobe", [])) + ([cfg["hair"]] if cfg.get("hair") else [])
    for group in groups:
        pick = None
        for key in group:
            for name, package in items:
                if package in used:
                    continue
                low = name.lower()
                # whole-token match on the item name (WI_Hair_S_BuzzCut -> hair, s, buzzcut); skip grooms
                # unless this is the hair group, so "shoe" can't pick WI_Mustache_S_Horseshoe
                tokens = low.replace("-", "_").split("_")
                is_groom = any(g in low for g in ("hair", "beard", "mustache", "moustache", "goatee",
                                                  "eyebrow", "eyelash", "fuzz"))
                if group is not cfg.get("hair") and is_groom:
                    continue
                if key in tokens or any(t.startswith(key) for t in tokens):
                    pick = (name, package)
                    break
            if pick:
                break
        if pick:
            if add_wardrobe_item(ch, pick[1], pick[0]):
                used.add(pick[1])
        else:
            log("wardrobe: nothing matches %s (MODE='list' shows what's installed)" % group)
    try:
        sub.on_edit_preview_collection(ch)
    except Exception:
        pass


# ----------------------------------------------------------------------------- 4/5. rig, textures, assemble
def rig_and_textures(sub, ch):
    try:
        p = unreal.MetaHumanCharacterAutoRiggingRequestParams()
        p.set_editor_property("blocking", True)
        p.set_editor_property("report_progress", False)
        p.set_editor_property("rig_type", unreal.MetaHumanRigType.JOINTS_ONLY)
        log("auto-rigging %s (cloud, blocking)..." % ch.get_name())
        sub.request_auto_rigging(ch, p)
    except Exception as exc:
        warn("auto-rig failed: %s (sign in when the editor asks, then re-run)" % exc)
    try:
        t = unreal.MetaHumanCharacterTextureRequestParams()
        t.set_editor_property("blocking", True)
        t.set_editor_property("report_progress", False)
        log("downloading high-res textures for %s (blocking)..." % ch.get_name())
        sub.request_texture_sources(ch, t)
    except Exception as exc:
        warn("texture request failed: %s" % exc)


def assemble(sub, ch, build_name):
    try:
        if not sub.can_build_meta_human(ch, True):
            warn("%s can't be assembled yet (see the log line above: usually not rigged / no textures)." % ch.get_name())
            return
    except Exception as exc:
        warn("can_build_meta_human failed: %s" % exc)
    try:
        params = unreal.MetaHumanCharacterEditorBuildParameters()
        params.set_editor_property("pipeline_type", unreal.MetaHumanDefaultPipelineType.OPTIMIZED)
        params.set_editor_property("pipeline_quality", unreal.MetaHumanQualityLevel.HIGH)
        params.set_editor_property("name_override", build_name)
        log("assembling %s -> %s (UE Optimized, High)..." % (ch.get_name(), build_name))
        sub.build_meta_human(ch, params)
        log("assembled %s" % build_name)
        # the assembly leaves its new assets unsaved in memory; write them now (a restart would lose them,
        # and the C++ only loads packages that exist on disk)
        for folder in (CHAR_DIR + "/Unpacked/" + build_name, ASSEMBLY_ROOT + "/" + build_name):
            try:
                if eal.does_directory_exist(folder):
                    eal.save_directory(folder, only_if_is_dirty=False, recursive=True)
                    log("saved %s" % folder)
            except Exception as exc:
                warn("couldn't save %s: %s" % (folder, exc))
    except Exception as exc:
        warn("assembly failed: %s" % exc)


def list_mode(sub):
    log("---- wardrobe items installed ----")
    for name, package in wardrobe_items():
        log("  %s   (%s)" % (name, package))
    for name in PROFILES:
        ch = load(CHAR_DIR + "/MHC_AH_" + name)
        if not ch or not sub or not open_for_edit(sub, ch):
            continue
        try:
            log("---- %s body constraints ----" % name)
            for c in sub.get_body_constraints(ch):
                log("  %s  [%s .. %s] target %s" % (prop(c, "name"), prop(c, "min_measurement"),
                                                    prop(c, "max_measurement"), prop(c, "target_measurement")))
            skin = prop(ch, "skin_settings")
            log("---- %s skin settings: %s" % (name, skin))
        except Exception as exc:
            warn("list failed for %s: %s" % (name, exc))


# ----------------------------------------------------------------------------- 6. manifest
def find_blueprint(name, cfg):
    candidates = []
    if MANUAL_BLUEPRINTS.get(name):
        candidates.append(MANUAL_BLUEPRINTS[name])
    b = cfg["build_name"]
    candidates += ["%s/%s/BP_%s" % (ASSEMBLY_ROOT, b, b), "%s/%s/BP_%s" % (ASSEMBLY_ROOT, name, name)]
    for c in candidates:
        bp = load(c)
        if bp:
            return bp
    # anywhere in /Game
    for data in assets_of_class("/Script/Engine", "Blueprint"):
        if str(data.asset_name) in ("BP_" + b, "BP_" + name):
            return load(str(data.package_name))
    return None


def blueprint_components(bp):
    """[(variable name, parent variable name, component template)] from the Blueprint's construction tree."""
    out = []
    try:
        sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        lib = unreal.SubobjectDataBlueprintFunctionLibrary
        for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
            data = lib.get_data(handle)
            if not lib.is_component(data):
                continue
            try:
                obj = lib.get_object_for_blueprint(data, bp)
            except Exception:
                obj = lib.get_associated_object(data)
            parent_name = ""
            try:
                parent = lib.get_data(lib.get_parent_handle(data))
                parent_name = str(lib.get_variable_name(parent))
            except Exception:
                pass
            out.append((str(lib.get_variable_name(data)), parent_name, obj))
    except Exception as exc:
        warn("couldn't read %s's components: %s" % (bp.get_name(), exc))
    return out


def folder_meshes(folder):
    meshes = []
    for data in assets_of_class("/Script/Engine", "SkeletalMesh", (folder,)):
        meshes.append((str(data.asset_name), str(data.package_name)))
    return meshes


def full_path(package):
    return package + "." + package.rsplit("/", 1)[-1] if package and "." not in package else package


def profile_entry(name, cfg):
    bp = find_blueprint(name, cfg)
    entry = {"body": "", "face": "", "clothing": [], "grooms": [], "anims": {}}
    folder = ""
    if bp:
        folder = bp.get_path_name().rsplit("/", 1)[0]
        log("%s: reading %s" % (name, bp.get_path_name()))
        for var, parent, comp in blueprint_components(bp):
            if comp is None:
                continue
            if isinstance(comp, unreal.SkeletalMeshComponent):
                mesh = prop(comp, "skeletal_mesh_asset", "skinned_asset", "skeletal_mesh")
                path = object_path(mesh) if mesh else ""
                if not path:
                    continue
                low = var.lower()
                if low == "body" or (not entry["body"] and "body" in low):
                    entry["body"] = path
                elif low == "face" or "face" in low or "head" in low:
                    entry["face"] = path
                else:
                    entry["clothing"].append(path)
            elif comp.get_class().get_name() == "GroomComponent":
                groom = prop(comp, "groom_asset")
                binding = prop(comp, "binding_asset")
                if groom:
                    entry["grooms"].append({"groom": object_path(groom),
                                            "binding": object_path(binding) if binding else "",
                                            "parent": "body" if parent.lower() == "body" else "face"})
    else:
        folder = "%s/%s" % (ASSEMBLY_ROOT, cfg["build_name"])
        if not eal.does_directory_exist(folder):
            log("%s: not assembled yet (no BP_%s) - skipped" % (name, cfg["build_name"]))
            return None
    # Fill gaps from the folder layout (Body/, Face/, Clothing/)
    if folder and (not entry["body"] or not entry["face"] or not entry["clothing"]):
        for mesh_name, package in folder_meshes(folder):
            low = mesh_name.lower()
            if not entry["body"] and "body" in low:
                entry["body"] = full_path(package)
            elif not entry["face"] and ("face" in low or "head" in low):
                entry["face"] = full_path(package)
            elif "/clothing/" in package.lower() and full_path(package) not in entry["clothing"]:
                entry["clothing"].append(full_path(package))
    if not entry["body"]:
        warn("%s: no body mesh found under %s" % (name, folder))
        return None
    body = load(entry["body"])
    try:
        phys = body.get_editor_property("physics_asset") if body else None
        if phys:
            entry["physics"] = object_path(phys)
    except Exception:
        pass
    for key in ("body_material_override", "overlay_material"):
        if cfg.get(key) and load(cfg[key]):
            entry[key] = cfg[key]
    log("%s: body %s, face %s, %d clothing, %d grooms" % (name, entry["body"], entry["face"] or "-",
                                                            len(entry["clothing"]), len(entry["grooms"])))
    return entry


# ----------------------------------------------------------------------------- 7. animation compatibility
def mark_compatible(body_skeleton):
    """Lets the MetaHuman body play the UE5 Mannequin clips (and the other way round)."""
    if not body_skeleton:
        return
    for path in MANNEQUIN_SKELETONS:
        manny = load(path)
        if not manny:
            continue
        for a, b in ((body_skeleton, manny), (manny, body_skeleton)):
            try:
                current = list(a.get_editor_property("compatible_skeletons") or [])
                names = [str(x) for x in current]
                if not any(b.get_path_name() in n for n in names):
                    current.append(b)
                    a.set_editor_property("compatible_skeletons", current)
                    eal.save_loaded_asset(a)
                    log("skeleton %s now lists %s as compatible" % (a.get_name(), b.get_name()))
            except Exception as exc:
                warn("couldn't mark %s compatible with %s: %s - do it by hand: open %s > Asset Details > "
                     "Compatible Skeletons > +" % (a.get_name(), b.get_name(), exc, a.get_name()))


def find_anims():
    anims = {}
    for key, paths in ANIM_CANDIDATES.items():
        for p in paths:
            if load(p):
                anims[key] = full_path(p)
                break
    if not anims:
        log("no UE5 Mannequin clips in the project - add them: Content Browser > Add > Add Feature or Content Pack > "
            "Third Person > Add to Project, then run MODE='manifest' again (enemies stand still until then).")
    return anims


def write_manifest():
    profiles = {}
    anims = find_anims()
    for name, cfg in PROFILES.items():
        entry = profile_entry(name, cfg)
        if not entry:
            continue
        body = load(entry["body"])
        skel = None
        try:
            skel = body.get_editor_property("skeleton") if body else None
        except Exception:
            pass
        if anims:
            mark_compatible(skel)
            entry["anims"] = dict(anims)
        profiles[name] = entry
    path = os.path.join(unreal.Paths.project_config_dir(), "AHMetaHumans.json")
    data = {"version": 1, "written_by": "Tools/create_operator_metahuman_ue59.py", "profiles": profiles}
    with open(path, "w") as f:
        json.dump(data, f, indent=2, sort_keys=True)
    log("wrote %s with %d profile(s): %s" % (os.path.abspath(path), len(profiles), ", ".join(sorted(profiles)) or "none"))
    if "Operator" not in profiles:
        log("No Operator yet: the player keeps the old arms until it's assembled.")


# ----------------------------------------------------------------------------- main
ONLY = [n.strip() for n in os.environ.get("AH_MH_ONLY", "").split(",") if n.strip()]


def build_all(sub):
    items = wardrobe_items()
    log("%d wardrobe items installed" % len(items))
    for name, cfg in PROFILES.items():
        if ONLY and name not in ONLY:
            continue
        ch = create_or_load_character(name)
        if not ch or not open_for_edit(sub, ch):
            continue
        set_body(sub, ch, cfg.get("body", {}))
        set_skin(sub, ch, cfg)
        dress(sub, ch, cfg, items)
        rig_and_textures(sub, ch)
        try:
            eal.save_loaded_asset(ch)
        except Exception:
            pass
        assemble(sub, ch, cfg["build_name"])
        try:
            sub.remove_object_to_edit(ch)
        except Exception:
            pass


def main():
    log("MODE = %s" % MODE)
    sub = subsystem() if MODE in ("list", "all", "build") else None
    if MODE == "list":
        list_mode(sub)
        return
    if MODE in ("all", "build"):
        if sub:
            build_all(sub)
        else:
            warn("skipping creation - continuing with the manifest so hand-made MetaHumans still work")
    if MODE in ("all", "manifest"):
        write_manifest()
    log("done. Press Play: the log shows 'OperatorArms: using ... (MetaHuman body, first-person)' and "
        "'[AHMetaHuman] <enemy> wears MetaHuman ...'.")


main()
