"""loose_ue59.py - things light enough to walk into and push out of the way (AMyFPSPawn::ShoveLoose): chairs, bins, trolleys.
As a module: loosen(static_mesh_component).   In the editor: py Tools/loose_ue59.py /Game/Maps/AH_Quarters     does a whole map that's already built, and saves it."""
import sys
import unreal as X
eal = X.EditorAssetLibrary
DST = "/Game/AnomalyHunter/Loose"
# mesh: how many hulls, kg, on wheels?
LOOSE = dict(SM_AH_StackingChair=(6, 6., False), SM_AH_StackingChair_Down=(6, 6., False), SM_AH_Q_Bin=(1, 9., False), SM_AH_InstrumentTrolley=(5, 24., True), SM_AH_InstrumentTrolley_Empty=(5, 18., True),
             SM_AH_Wheelchair=(6, 19., True), SM_AH_Q_LaundryTrolley=(4, 26., True), SM_AH_LowTable=(5, 13., False))


def put(o, k, v):
    try:
        o.set_editor_property(k, v)
        return True
    except Exception:
        return False


def castors():
    p = DST + "/PM_AH_Castors"
    if eal.does_asset_exist(p):
        return eal.load_asset(p)
    m = X.AssetToolsHelpers.get_asset_tools().create_asset("PM_AH_Castors", DST, X.PhysicalMaterial, X.PhysicalMaterialFactoryNew())
    for k, v in (("friction", .12), ("static_friction", .12), ("override_friction_combine_mode", True), ("friction_combine_mode", X.FrictionCombineMode.MIN)):
        put(m, k, v)
    eal.save_loaded_asset(m)
    return m


def copy_of(mesh):
    """a copy of it that physics can throw about: the others' collision is every triangle, and that can't move"""
    n = mesh.get_name()
    p = "%s/%s_Loose" % (DST, n)
    if eal.does_asset_exist(p):
        return eal.load_asset(p)
    m = eal.duplicate_asset(mesh.get_path_name().split(".")[0], p)
    if not m:
        return None
    sub = X.get_editor_subsystem(X.StaticMeshEditorSubsystem)
    if not sub.set_convex_decomposition_collisions(m, LOOSE[n][0], 18, 100000):
        sub.add_simple_collisions(m, X.ScriptingCollisionShapeType.BOX)
    put(m.get_editor_property("body_setup"), "collision_trace_flag", X.CollisionTraceFlag.CTF_USE_DEFAULT)
    eal.save_loaded_asset(m)
    return m


def loosen(c):
    """c is a StaticMeshComponent with one of LOOSE on it. True if it's loose now."""
    mesh = c.get_editor_property("static_mesh")
    if not mesh or mesh.get_name() not in LOOSE:
        return False
    m = copy_of(mesh)
    if not m:
        return False
    _, kg, wheels = LOOSE[mesh.get_name()]
    c.set_mobility(X.ComponentMobility.MOVABLE)
    c.set_static_mesh(m)
    c.set_collision_profile_name("BlockAllDynamic")
    put(c, "can_ever_affect_navigation", False)
    put(c, "component_tags", [X.Name("Loose")])
    c.set_simulate_physics(True)
    c.set_mass_override_in_kg("None", kg, True)
    c.set_linear_damping(.9 if wheels else .5)
    c.set_angular_damping(1.6)
    if wheels:
        c.set_phys_material_override(castors())
    return True


def whole_map(level):
    les, sub = X.get_editor_subsystem(X.LevelEditorSubsystem), X.get_editor_subsystem(X.EditorActorSubsystem)
    les.load_level(level)
    actors = sub.get_all_level_actors()
    on = [a.get_actor_location() for a in actors if a.get_class().get_name() == "AHPickup"]
    n = kept = 0
    for a in actors:
        if not isinstance(a, X.StaticMeshActor):
            continue
        o, e = a.get_actor_bounds(False)
        if any(abs(p.x - o.x) < e.x and abs(p.y - o.y) < e.y and p.z > o.z - e.z + 20. and p.z < o.z + e.z + 15. for p in on):
            kept += a.static_mesh_component.get_editor_property("static_mesh").get_name() in LOOSE if a.static_mesh_component.get_editor_property("static_mesh") else 0
            continue                                        # there's something to pick up standing on it
        n += loosen(a.static_mesh_component)
    les.save_current_level()
    X.log("[loose] %s: %d loose, %d left where they are" % (level, n, kept))


if __name__ in ("__main__", "x") and len(sys.argv) > 1 and sys.argv[1].startswith("/Game"):
    whole_map(sys.argv[1])
