"""Dump an inventory of the photoreal asset kit for map building (UE 5.9 editor Python).

Run in the editor:  py "Tools/inventory_assets_ue59.py"
Writes Saved/AssetInventory/inventory.json with every static mesh, decal material,
packed-level blueprint and material instance under the scanned roots, plus mesh
bounds (cm), Nanite state, collision and material slots, so map scripts can place
things on a grid without guessing sizes.
"""
import json, os
import unreal

ROOTS = ["/Game/DerelictCorridor", "/Game/Fab", "/Game/Megascans", "/Game/MSPresets",
         "/Game/Generated", "/Game/ProceduralVegetation", "/Game/PVE"]

reg = unreal.AssetRegistryHelpers.get_asset_registry()
out = {"meshes": [], "blueprints": [], "decals": [], "materials": [], "other": {}, "roots": []}

def cls_name(ad):
    try:
        return str(ad.asset_class_path.asset_name)
    except Exception:
        return str(ad.asset_class)

for root in ROOTS:
    if not unreal.EditorAssetLibrary.does_directory_exist(root):
        continue
    out["roots"].append(root)
    flt = unreal.ARFilter(package_paths=[root], recursive_paths=True)
    for ad in reg.get_assets(flt):
        c = cls_name(ad)
        path = str(ad.package_name) + "." + str(ad.asset_name)
        if c == "StaticMesh":
            m = unreal.EditorAssetLibrary.load_asset(path)
            if not m:
                continue
            b = m.get_bounding_box()
            size = b.max - b.min
            try:
                nanite = bool(m.get_editor_property("nanite_settings").enabled)
            except Exception:
                nanite = None
            try:
                body = m.get_editor_property("body_setup")
                coll = str(body.get_editor_property("collision_trace_flag")) if body else "none"
            except Exception:
                coll = "?"
            mats = []
            try:
                for sm in m.get_editor_property("static_materials"):
                    mi = sm.get_editor_property("material_interface")
                    mats.append(mi.get_path_name() if mi else None)
            except Exception:
                pass
            out["meshes"].append({
                "path": path,
                "size": [round(size.x, 1), round(size.y, 1), round(size.z, 1)],
                "min": [round(b.min.x, 1), round(b.min.y, 1), round(b.min.z, 1)],
                "max": [round(b.max.x, 1), round(b.max.y, 1), round(b.max.z, 1)],
                "nanite": nanite, "collision": coll, "materials": mats,
                "tris": m.get_num_triangles(0) if hasattr(m, "get_num_triangles") else None,
            })
        elif c in ("Blueprint", "BlueprintGeneratedClass"):
            out["blueprints"].append(path)
        elif c in ("MaterialInstanceConstant", "Material"):
            (out["decals"] if "Decal" in path else out["materials"]).append(path)
        else:
            out["other"].setdefault(c, 0)
            out["other"][c] += 1

d = os.path.join(unreal.Paths.project_saved_dir(), "AssetInventory")
os.makedirs(d, exist_ok=True)
fn = os.path.join(d, "inventory.json")
with open(fn, "w") as f:
    json.dump(out, f, indent=1)
unreal.log("INVENTORY: %d meshes, %d blueprints, %d decals, %d materials -> %s" % (
    len(out["meshes"]), len(out["blueprints"]), len(out["decals"]), len(out["materials"]), fn))
