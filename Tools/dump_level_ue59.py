"""Dump every actor of the open level to Saved/AssetInventory/<Map>_actors.json (UE 5.9 editor Python).

Run in the editor with the map open:  py "Tools/dump_level_ue59.py"
Optional: set unreal env MAP before running, e.g.  py "Tools/dump_level_ue59.py" /Game/Maps/Foo
(the script loads that map first; asks nothing, saves nothing).
For each actor: label, class, folder, tags, location/rotation/scale, world bounds, and for mesh actors the
mesh path + materials; for lights the type, intensity, units, colour, temperature, radius, IES and
shadow/MegaLights flags; for post-process volumes the overridden settings; for packed level actors /
level instances the source level. Used by the map-building agents to rebuild the A-07 layout photoreal.
"""
import json, os, sys
import unreal

Tag = "[DumpLevel]"
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if len(sys.argv) > 1 and sys.argv[1].startswith("/Game/"):
    les.load_level(sys.argv[1])

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
name = world.get_name()

def v(x):
    return [round(x.x, 1), round(x.y, 1), round(x.z, 1)]

def r(x):
    return {"roll": round(x.roll, 2), "pitch": round(x.pitch, 2), "yaw": round(x.yaw, 2)}

def safe(fn, default=None):
    try:
        return fn()
    except Exception:
        return default

out = []
for a in eas.get_all_level_actors():
    t = a.get_actor_transform()
    origin, extent = a.get_actor_bounds(False)
    e = {
        "label": a.get_actor_label(), "class": a.get_class().get_name(),
        "folder": str(a.get_folder_path()), "tags": [str(x) for x in a.tags],
        "loc": v(t.translation), "rot": r(t.rotation.rotator()), "scale": v(t.scale3d),
        "bounds_center": v(origin), "bounds_extent": v(extent),
    }
    smcs = a.get_components_by_class(unreal.StaticMeshComponent)
    if smcs:
        meshes = []
        for c in smcs[:8]:
            m = c.get_editor_property("static_mesh")
            mats = [safe(lambda i=i: c.get_material(i).get_path_name()) for i in range(min(c.get_num_materials(), 6))]
            meshes.append({"mesh": m.get_path_name() if m else None, "materials": mats,
                           "rel_loc": v(c.get_editor_property("relative_location")),
                           "rel_scale": v(c.get_editor_property("relative_scale3d"))})
        e["meshes"] = meshes
        if len(smcs) > 8:
            e["mesh_count"] = len(smcs)
    for c in a.get_components_by_class(unreal.LightComponent)[:2]:
        L = {"type": c.get_class().get_name(), "intensity": safe(lambda: c.get_editor_property("intensity")),
             "units": str(safe(lambda: c.get_editor_property("intensity_units"))),
             "color": safe(lambda: [c.get_editor_property("light_color").r, c.get_editor_property("light_color").g,
                                    c.get_editor_property("light_color").b]),
             "use_temp": safe(lambda: c.get_editor_property("use_temperature")),
             "temp": safe(lambda: c.get_editor_property("temperature")),
             "radius": safe(lambda: c.get_editor_property("attenuation_radius")),
             "source_radius": safe(lambda: c.get_editor_property("source_radius")),
             "outer_cone": safe(lambda: c.get_editor_property("outer_cone_angle")),
             "ies": safe(lambda: c.get_editor_property("ies_texture").get_path_name()),
             "shadows": safe(lambda: c.get_editor_property("cast_shadows")),
             "megalights": str(safe(lambda: c.get_editor_property("allow_mega_lights"))),
             "mobility": str(safe(lambda: c.get_editor_property("mobility")))}
        e.setdefault("lights", []).append(L)
    if isinstance(a, unreal.PostProcessVolume):
        s = a.get_editor_property("settings")
        pp = {}
        for k in dir(s):
            if k.startswith("override_") and safe(lambda k=k: s.get_editor_property(k)):
                key = k[len("override_"):]
                pp[key] = str(safe(lambda key=key: s.get_editor_property(key)))[:120]
        e["pp"] = pp
        e["unbound"] = safe(lambda: a.get_editor_property("unbound"))
    wa = safe(lambda: a.get_editor_property("world_asset"))
    if wa:
        e["level_instance"] = str(wa.get_path_name()) if hasattr(wa, "get_path_name") else str(wa)
    for comp_cls, key in ((unreal.DecalComponent, "decal"),):
        for c in a.get_components_by_class(comp_cls)[:1]:
            e[key] = {"material": safe(lambda: c.get_decal_material().get_path_name()),
                      "size": safe(lambda: v(c.get_editor_property("decal_size")))}
    out.append(e)

d = os.path.join(unreal.Paths.project_saved_dir(), "AssetInventory")
os.makedirs(d, exist_ok=True)
fn = os.path.join(d, name + "_actors.json")
with open(fn, "w") as f:
    json.dump({"map": world.get_path_name(), "actors": out}, f, indent=1)
unreal.log("%s %d actors -> %s" % (Tag, len(out), fn))
