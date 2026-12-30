"""place_guns_ue59.py - Tools > Execute Python Script. Puts the five other guns, and something to put in them, where he'll find them:
one new one a floor, each somewhere it makes sense. Safe to run again (it takes away what it put down last time). Run it after a floor's been rebuilt.
x, y in metres the way the layouts have them (y down the page); the height is found, by looking down from `over`."""
import unreal as X

K = dict(REVOLVER=1, PUMP=2, SMG=3, SAWN=4, CARBINE=5)
ROUNDS = {1: 6, 2: 5, 3: 26, 4: 4, 5: 24}
#        gun or its ammunition, x, y, look down from (m), turned
PUT = dict(
    AH_Quarters=[("REVOLVER", 63.7, 13.1, 1.6, 40), ("+REVOLVER", 64.9, 13.2, 1.6, 0), ("+REVOLVER", 25.9, 50.2, .6, 0), ("+REVOLVER", 81.6, 47.6, .6, 0), ("+REVOLVER", 19.9, 30.5, .6, 0)],
    AH_Farm=[("SAWN", 22.0, 9.5, 1.6, 15), ("+SAWN", 23.9, 9.7, 1.6, 0), ("+SAWN", 14.7, 6.6, .6, 0), ("+SAWN", 89.3, 43.4, .6, 0), ("+REVOLVER", 72.3, 49.9, .6, 0), ("+SAWN", 45.8, 61.4, .6, 0)],
    AH_Archive=[("PUMP", 55.9, 31.4, 5.2, 100), ("+PUMP", 54.6, 31.2, 5.2, 0), ("+PUMP", 58.8, 61.8, .6, 0), ("+PUMP", 26.0, 37.9, .6, 0), ("+REVOLVER", 54.8, 17.2, .6, 0), ("+PUMP", 79.3, 41.3, 5.2, 0)],
    AH_Lockdown=[("SMG", 82.0, 43.2, .6, 70), ("+SMG", 83.0, 43.0, .6, 0), ("+SMG", 69.6, 43.4, .6, 0), ("CARBINE", 87.2, 27.1, .6, 20), ("+CARBINE", 88.1, 26.8, .6, 0), ("+CARBINE", 88.6, 44.3, .6, 0), ("+PUMP", 70.9, 54.6, .6, 0)])


def ground(W, x, y, over):
    top = X.Vector(100. * x, -100. * y, 100. * over)
    for complex_ in (True, False):
        for ch in (X.TraceTypeQuery.TRACE_TYPE_QUERY1, X.TraceTypeQuery.TRACE_TYPE_QUERY2):
            hit = X.SystemLibrary.line_trace_single(W, top, top - X.Vector(0, 0, 100. * over + 60.), ch, complex_, [], X.DrawDebugTrace.NONE, True)
            if hit: return hit.to_tuple()[4]


class Placer:
    """A floor that's only just been opened has nothing solid in it for a moment, so: open, wait, put, save, next."""
    def __init__(s):
        s.todo = list(PUT.items()); s.over = False; s.wait = 0; s.level = None; s.cls = X.load_class(None, "/Script/MyProject5.AHPickup"); s.tick = X.register_slate_post_tick_callback(s.go)

    def go(s, dt):
        try:
            s.wait -= 1
            if s.wait > 0: return
            if s.level: s.put()
            while s.todo:
                s.level, s.things = s.todo.pop(0); path = "/Game/Maps/" + s.level
                if X.EditorAssetLibrary.does_asset_exist(path):
                    X.get_editor_subsystem(X.LevelEditorSubsystem).load_level(path); s.wait = 90; return
                X.log_warning("[place] no " + s.level); s.level = None
            X.unregister_slate_post_tick_callback(s.tick); s.over = True; X.log("[place] done")
        except Exception as e:
            X.unregister_slate_post_tick_callback(s.tick); s.over = True; X.log_warning("[place] %s" % e); X.log("[place] done")

    def put(s):
        A = X.get_editor_subsystem(X.EditorActorSubsystem); W = X.get_editor_subsystem(X.UnrealEditorSubsystem).get_editor_world(); level, s.level = s.level, None
        for a in A.get_all_level_actors():
            if a.get_actor_label().startswith("NewGun_"): A.destroy_actor(a)
        for n, (what, x, y, over, yaw) in enumerate(s.things):
            ammo = what[0] == "+"; kind = K[what.lstrip("+")]; at = ground(W, x, y, over)
            if not at:
                at = X.Vector(100. * x, -100. * y, 1. if over < 3. else 100. * (over - 1.6)); X.log_warning("[place] %s %s: nothing under it, so on the floor" % (level, what))
            a = A.spawn_actor_from_class(s.cls, at + X.Vector(0, 0, .2), X.Rotator(0, 0, yaw)); a.set_actor_label("NewGun_%02d_%s" % (n, what.replace("+", "for_"))); a.set_folder_path("Game/Guns")
            a.set_editor_property("type", X.AHPickupType.MAGAZINE if ammo else X.AHPickupType.GUN); a.set_editor_property("gun_kind", kind); a.set_editor_property("rounds", ROUNDS[kind])
            X.log("[place] %s %s at %.2f %.2f %.2f" % (level, what, at.x / 100., -at.y / 100., at.z / 100.))
        X.get_editor_subsystem(X.LevelEditorSubsystem).save_current_level()


PLACER = Placer()
