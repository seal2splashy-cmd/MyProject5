"""gloom_ue59.py - a building where nobody changes the tubes. Inside the Unreal Editor 5.9:   py ".../gloom_ue59.py" [floor ...]
About a quarter of the ceiling lights are dead and another sixth are on their way, tube and all; never two dead ones next to each other, never the first one you see.
And in the baths, the light that comes up through the water. Run it as often as you like: it knows what everything was to begin with."""
import hashlib
import sys

import unreal as u

eal, mel = u.EditorAssetLibrary, u.MaterialEditingLibrary
MAPS = dict(hospital="AH_Hospital_F1", quarters="AH_Quarters", farm="AH_Farm", archive="AH_Archive", lockdown="AH_Lockdown")
DEAD, WEAK = .26, .43
DST = "/Game/AnomalyHunter/Surfaces/Lamps"


def look(mi, how, level):
    """the same tube, that much of it"""
    base = mi.get_name().split("__")[0]
    p = "%s/%s__%s" % (DST, base, how)
    if not eal.does_asset_exist(p):
        eal.duplicate_asset(mi.get_path_name().split(".")[0], p)
    n = eal.load_asset(p)
    was = mel.get_material_instance_scalar_parameter_value(mi, "Glow")
    mel.set_material_instance_scalar_parameter_value(n, "Glow", max(was * level, .0002))
    mel.update_material_instance(n)
    eal.save_loaded_asset(n)
    return n


LOOKS = {}


def gloom(floor):
    A = u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
    lights = [a for a in A if isinstance(a, u.Light)]
    start = next((a.get_actor_location() for a in A if isinstance(a, u.PlayerStart)), None)
    flat = lambda p, q: ((p.x - q.x) ** 2 + (p.y - q.y) ** 2) ** .5
    dead, n = [], dict(dead=0, weak=0, fine=0)
    lamps = [a for a in A if isinstance(a, u.StaticMeshActor) and a.static_mesh_component.static_mesh and "CeilingLight" in a.static_mesh_component.static_mesh.get_name()]
    lamps.sort(key=lambda a: (round(a.get_actor_location().x), round(a.get_actor_location().y)))
    for a in lamps:
        p, c, T = a.get_actor_location(), a.static_mesh_component, [str(t) for t in a.get_editor_property("tags")]
        L = [l for l in lights if flat(l.get_actor_location(), p) < 40. and abs(l.get_actor_location().z - p.z) < 60.]
        if not L or any(t.startswith("Bad_") for t in T):
            continue
        dice = int(hashlib.md5(("%s %.0f %.0f" % (floor, p.x, p.y)).encode()).hexdigest()[:6], 16) / 16777216.
        near = min([flat(p, q) for q in dead] or [1e9])
        how = "fine" if start and flat(p, start) < 600. else "dead" if dice < DEAD and near > 700. else "weak" if dice < WEAK else "fine"
        level = dict(dead=0., weak=.24, fine=1.)[how]
        if how == "dead":
            dead.append(p)
        n[how] += 1
        for l in L:
            q = l.light_component if hasattr(l, "light_component") else l.get_component_by_class(u.LightComponent)
            K = [str(t) for t in l.get_editor_property("tags")]
            was = next((float(t[4:]) for t in K if t.startswith("Was_")), None)
            if was is None:
                was = q.get_editor_property("intensity")
                l.set_editor_property("tags", [u.Name(t) for t in K + ["Was_%.3f" % was]])
            q.set_intensity(was * level)
        for i in range(c.get_num_materials()):
            m = c.get_material(i)
            if not isinstance(m, u.MaterialInstanceConstant):
                continue
            base = m.get_name().split("__")[0]
            if base != m.get_name():                                       # it's been done before: start from what it was
                m = LOOKS.get(base) or next((eal.load_asset(q) for q in ("/Game/AnomalyHunter/Hospital/Materials/" + base, "/Game/AnomalyHunter/Quarters/Materials/" + base) if eal.does_asset_exist(q)), None)
            if not m or "Glow" not in [str(k) for k in mel.get_scalar_parameter_names(m)]:
                continue
            LOOKS[base] = m
            if how != "fine" and base + how not in LOOKS:
                LOOKS[base + how] = look(m, how, 0. if how == "dead" else .20)
            c.set_material(i, m if how == "fine" else LOOKS[base + how])
    u.log("[gloom] %s: %s of %d" % (floor, n, len(lamps)))
    if floor == "quarters":
        ripples(A)


def ripples(A):
    """under the surface, looking up"""
    m = eal.load_asset("/Game/AnomalyHunter/Surfaces/Air/M_AH_Caustics")
    sub = u.get_editor_subsystem(u.EditorActorSubsystem)
    for a in A:
        if a.get_actor_label().startswith("Ripples_"):
            sub.destroy_actor(a)
    if not m:
        return
    for k, (x, y, lumens) in enumerate(((14.5, 13.2, 5200.), (20.5, 18.8, 5200.))):
        a = sub.spawn_actor_from_class(u.SpotLight, u.Vector(100. * x, -100. * y, 6.), u.Rotator())
        a.set_actor_label("Ripples_%d" % k)
        a.set_folder_path(u.Name("Lights"))
        a.set_editor_property("tags", [u.Name("Day")])
        a.set_actor_rotation(u.Rotator(pitch=89., yaw=40. * k, roll=0.), False)
        c = a.spot_light_component
        c.set_mobility(u.ComponentMobility.MOVABLE)
        c.set_editor_property("intensity_units", u.LightUnits.LUMENS)
        c.set_intensity(lumens)
        c.set_editor_property("allow_mega_lights", False)                   # they don't do light functions
        c.set_attenuation_radius(1500.)
        c.set_outer_cone_angle(72.)
        c.set_inner_cone_angle(50.)
        c.set_light_color(u.LinearColor(.50, .95, .90, 1.))
        c.set_editor_property("source_radius", 1.)
        c.set_editor_property("cast_shadows", True)
        c.set_editor_property("volumetric_scattering_intensity", .3)
        c.set_light_function_material(m)
    u.log("[gloom] ripples")


def run(names=()):
    if not eal.does_directory_exist(DST):
        eal.make_directory(DST)
    les = u.get_editor_subsystem(u.LevelEditorSubsystem)
    for f in names or MAPS:
        if eal.does_asset_exist("/Game/Maps/" + MAPS[f]):
            les.load_level("/Game/Maps/" + MAPS[f])
            gloom(f)
            les.save_current_level()


if __name__ in ("__main__", "x"):
    run(sys.argv[1:])
