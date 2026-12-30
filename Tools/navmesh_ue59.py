"""navmesh_ue59.py - a nav mesh fine enough to go through a 90 cm door (the engine's usual 19 cm squares aren't), built, waited for and saved.
As a module: rebuild(then).   In the editor: py Tools/navmesh_ue59.py /Game/Maps/AH_Quarters"""
import sys
import unreal as X


TAG = "AH_DoorLink"


def shut(world, doors, far=(110., 80.)):
    """the doors nobody can plan a way through, though they'd fit (a hole that falls badly across the squares)"""
    N, o = X.NavigationSystemV1, []
    def on(p):
        q = N.project_point_to_navigation(world, p, None, None, X.Vector(45., 45., 90.))
        q = q[-1] if isinstance(q, tuple) else q
        return q if q and (q - p).length() < 200. and q.length() > .01 else None
    for d in doors:
        if d.get_editor_property("locked") or d.get_editor_property("height") < 150. or d.actor_has_tag("Iron"):        # iron: they don't go through those (AHKept.h)
            continue
        m, f, ends = d.get_actor_location(), d.get_actor_forward_vector(), None
        for g in far:
            a, b = on(m + f * g), on(m - f * g)
            if a and b:
                ends = (a, b)
                p = N.find_path_to_location_synchronously(world, a, b)
                if p and p.is_valid() and not p.is_partial() and p.get_path_length() < 420.:
                    break
        else:
            o.append((d, ends))
    return o


def rebuild(then=None, say=X.log):
    sub, les = X.get_editor_subsystem(X.EditorActorSubsystem), X.get_editor_subsystem(X.LevelEditorSubsystem)
    world = X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world()
    run = lambda c: X.SystemLibrary.execute_console_command(world, c)
    meshes = lambda: [a for a in sub.get_all_level_actors() if isinstance(a, X.RecastNavMesh)]
    def fine():
        for a in meshes():
            a.set_editor_property("agent_radius", 31.)                 # six squares. (Less than 30 and it no longer counts as the default agent's)
            p = a.get_editor_property("nav_mesh_resolution_params")
            for k in range(len(p)):
                q = p[k]
                q.import_text("(CellSize=5.200000,CellHeight=6.000000,AgentMaxStepHeight=33.000000)")      # over what's come down, but not onto a chair and off it onto the table
                p[k] = q
            a.set_editor_property("nav_mesh_resolution_params", p)
            say("nav mesh squares: %s" % [q.export_text() for q in a.get_editor_property("nav_mesh_resolution_params")])
    for a in sub.get_all_level_actors():
        if TAG in [str(q) for q in a.get_editor_property("tags")]:
            sub.destroy_actor(a)
    fine()
    run("RebuildNavigation")
    t = dict(t=0., quiet=0., again=not meshes(), linked=False)
    X.AH_NAV_BUSY = True                                            # whoever opens the next level: not yet
    def later(dt):
        t["t"] += dt
        try:
            busy = X.NavigationSystemV1.is_navigation_being_built(world)
        except Exception:
            X.unregister_slate_post_tick_callback(t["h"])
            X.AH_NAV_BUSY = False
            X.log_error("[nav] the level was closed before its nav mesh was done. Build it again")
            return
        t["quiet"] = 0. if busy else t["quiet"] + dt
        if t["quiet"] < 4. and t["t"] < 300.:
            return
        if t["again"]:                                              # there wasn't one until just now
            t.update(again=False, quiet=0.)
            fine()
            run("RebuildNavigation")
            return
        doors = [a for a in sub.get_all_level_actors() if a.get_class().get_name() == "AHDoor"]
        left = shut(world, doors)
        if not t["linked"]:
            t.update(linked=True, quiet=0.)
            n = 0
            for d, ends in left:
                if not ends:
                    continue
                m = d.get_actor_location()
                a = sub.spawn_actor_from_class(X.NavLinkProxy, m, X.Rotator())
                k = X.NavigationLink()
                for q, v in (("left", ends[0] - m), ("right", ends[1] - m), ("direction", X.NavLinkDirection.BOTH_WAYS)):
                    k.set_editor_property(q, v)
                a.set_editor_property("point_links", [k])
                a.set_editor_property("tags", [X.Name(TAG)])
                a.set_actor_label("Link_" + d.get_actor_label())
                a.set_folder_path(d.get_folder_path())
                n += 1
            if n:
                run("RebuildNavigation")
                return
        X.unregister_slate_post_tick_callback(t["h"])
        say("%d doors, linked by hand: %d, still shut to them: %s" % (len(doors), sum(TAG in [str(q) for q in a.get_editor_property("tags")] for a in sub.get_all_level_actors()), [d.get_actor_label() for d, _ in left]))
        for a in meshes():
            try:
                a.set_editor_property("runtime_generation", X.RuntimeGenerationType.DYNAMIC)
            except Exception as e:
                say("nav mesh: %s" % e)
        les.save_current_level()
        X.AH_NAV_BUSY = False
        say("nav mesh saved after %.0f s" % t["t"])
        if then:
            then()
    t["h"] = X.register_slate_post_tick_callback(later)


if __name__ in ("__main__", "x") and len(sys.argv) > 1 and sys.argv[1].startswith("/Game"):
    X.get_editor_subsystem(X.LevelEditorSubsystem).load_level(sys.argv[1])
    rebuild(say=lambda s: X.log("[nav] " + s))
