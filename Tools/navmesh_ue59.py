"""navmesh_ue59.py - a nav mesh fine enough to go through a 90 cm door (the engine's usual 19 cm squares aren't), built, waited for and saved.
As a module: rebuild(then).   In the editor: py Tools/navmesh_ue59.py /Game/Maps/AH_Quarters"""
import sys
import unreal as X


def rebuild(then=None, say=X.log):
    sub, les = X.get_editor_subsystem(X.EditorActorSubsystem), X.get_editor_subsystem(X.LevelEditorSubsystem)
    world = X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world()
    run = lambda c: X.SystemLibrary.execute_console_command(world, c)
    meshes = lambda: [a for a in sub.get_all_level_actors() if isinstance(a, X.RecastNavMesh)]
    def fine():
        for a in meshes():
            p = a.get_editor_property("nav_mesh_resolution_params")
            for k in range(len(p)):
                q = p[k]
                q.import_text("(CellSize=5.000000,CellHeight=6.000000,AgentMaxStepHeight=45.000000)")
                p[k] = q
            a.set_editor_property("nav_mesh_resolution_params", p)
            say("nav mesh squares: %s" % [q.export_text() for q in a.get_editor_property("nav_mesh_resolution_params")])
    fine()
    run("RebuildNavigation")
    t = dict(t=0., quiet=0., again=not meshes())
    def later(dt):
        t["t"] += dt
        busy = X.NavigationSystemV1.is_navigation_being_built(world)
        t["quiet"] = 0. if busy else t["quiet"] + dt
        if t["quiet"] < 4. and t["t"] < 300.:
            return
        if t["again"]:                                              # there wasn't one until just now
            t.update(again=False, quiet=0.)
            fine()
            run("RebuildNavigation")
            return
        X.unregister_slate_post_tick_callback(t["h"])
        for a in meshes():
            try:
                a.set_editor_property("runtime_generation", X.RuntimeGenerationType.DYNAMIC)
            except Exception as e:
                say("nav mesh: %s" % e)
        les.save_current_level()
        say("nav mesh saved after %.0f s" % t["t"])
        if then:
            then()
    t["h"] = X.register_slate_post_tick_callback(later)


if __name__ in ("__main__", "x") and len(sys.argv) > 1 and sys.argv[1].startswith("/Game"):
    X.get_editor_subsystem(X.LevelEditorSubsystem).load_level(sys.argv[1])
    rebuild(say=lambda s: X.log("[nav] " + s))
