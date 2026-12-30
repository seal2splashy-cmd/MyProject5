"""damp_ue59.py - run INSIDE the Unreal Editor 5.9, after a floor's been built and dressed (and air_ue59.py, once):   py ".../damp_ue59.py" [floor ...]
Drips (AAHDrip) and cold air (AAHCold), where damp.py says. A drip only goes where there's a flat bit of ceiling with open floor under it. Only replaces its own actors."""
import importlib
import os
import sys

import unreal as X

PROJECT = X.Paths.convert_relative_path_to_full(X.Paths.project_dir())
sys.path.insert(0, os.path.join(PROJECT, "Tools"))
import damp
importlib.reload(damp)
MAPS = dict(hospital="AH_Hospital_F1", quarters="AH_Quarters", farm="AH_Farm", archive="AH_Archive", lockdown="AH_Lockdown")
def world(p): return X.Vector(100. * p[0], -100. * p[1], 100. * p[2])


def place(floor):
    sub = X.get_editor_subsystem(X.EditorActorSubsystem)
    for a in sub.get_all_level_actors():
        if isinstance(a, (X.AHDrip, X.AHCold)):
            sub.destroy_actor(a)
    w = X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world()
    def ray(a, b):
        h = X.SystemLibrary.line_trace_single(w, a, b, X.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], X.DrawDebugTrace.NONE, True)
        t = h.to_tuple() if h else None
        return (t[5], t[7]) if t and t[0] else None
    drips, cold = damp.floor(floor)
    n = no = 0
    for q in drips:
        p = world(q["at"])
        mid = X.Vector(p.x, p.y, 110.)
        up, down = ray(mid, X.Vector(p.x, p.y, p.z + 60.)), ray(mid, X.Vector(p.x, p.y, -260.))
        if not up or not down or up[1].z > -.9 or down[1].z < .97 or up[0].z < 180. and p.z > 200.:
            no += 1
            continue
        # the floor's got to be flat for as far as the puddle goes
        r = 100. * q["puddle"] * .7
        if any(k is None or abs(k[0].z - down[0].z) > 1.2 for k in (ray(mid + v, X.Vector(p.x, p.y, -260.) + v) for v in (X.Vector(r, 0, 0), X.Vector(-r, 0, 0), X.Vector(0, r, 0), X.Vector(0, -r, 0)))):
            no += 1
            continue
        a = sub.spawn_actor_from_class(X.AHDrip, up[0] - X.Vector(0, 0, .2), X.Rotator())
        a.set_editor_property("every", q["every"])
        a.set_editor_property("puddle", 100. * q["puddle"])
        a.set_editor_property("soft", q["soft"])
        a.set_actor_label("Drip_%02d" % n)
        a.set_folder_path(X.Name("Dressing/Damp"))
        n += 1
    for i, q in enumerate(cold):
        a = sub.spawn_actor_from_class(X.AHCold, world(q["at"]), X.Rotator())
        a.set_editor_property("half", X.Vector(*[100. * v for v in q["half"]]))
        a.set_editor_property("cold", q["cold"])
        a.set_actor_label("Cold_%02d" % i)
        a.set_folder_path(X.Name("Dressing/Damp"))
    X.log("[damp] %s: %d drips (%d had nowhere to land), %d cold places" % (floor, n, no, len(cold)))


def run(names=()):
    les = X.get_editor_subsystem(X.LevelEditorSubsystem)
    for f in names or MAPS:
        if X.EditorAssetLibrary.does_asset_exist("/Game/Maps/" + MAPS[f]):
            # a map that's only just been opened has no walls to feel for: they're still being got ready. So open it, wait, and then run this
            if X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world().get_name() != MAPS[f]:
                les.load_level("/Game/Maps/" + MAPS[f])
            place(f)
            les.save_current_level()


if __name__ in ("__main__", "x"):
    run(sys.argv[1:])
