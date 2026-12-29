"""leaves_ue59.py - anything made of thin bits (leaves, grass, wire) keeps its area as Nanite simplifies it, instead of going bald ten metres off.
Tools > Execute Python Script: does every one there is. The builders' meshes() ask keep() for each new one."""
import unreal as X
LEAFY = dict(Quarters=("Q", ("PlasticPalm",)), Farm=("F", ("G_", "Root_")), Archive=("A", ("Hedge_", "Tree_", "Bracken", "LaneGrass")), Lockdown=("L", ("Grass_", "Lawn", "Tree", "CableFall", "Nest")))


def keep(ns, name):
    """ns: a mesh's Nanite settings. True: it's one of those, and now they say so"""
    if not any(name.startswith("SM_AH_%s_%s" % (k, n)) for k, all_ in LEAFY.values() for n in all_): return False
    kind = getattr(X, "NaniteShapePreservation", None)
    for prop, value in (("shape_preservation", getattr(kind, "PRESERVE_AREA", None) if kind else None), ("preserve_area", True)):
        if value is None: continue
        try: ns.set_editor_property(prop, value); return True
        except Exception: pass
    X.log_warning("[leaves] nothing in %s about area" % [q for q in dir(ns) if not q.startswith("_")]); return False


if __name__ in ("__main__", "x"):
    eal, sub, n = X.EditorAssetLibrary, X.get_editor_subsystem(X.StaticMeshEditorSubsystem), 0
    for floor in LEAFY:
        for path in eal.list_assets("/Game/AnomalyHunter/%s/Meshes" % floor, False):
            name = path.rsplit("/", 1)[1].split(".")[0]; m = eal.load_asset(path) if name.startswith("SM_AH_") and any(name[8:].startswith(k) for k in LEAFY[floor][1]) else None
            if not isinstance(m, X.StaticMesh): continue
            ns = m.get_editor_property("nanite_settings")
            if ns.get_editor_property("enabled") and keep(ns, name): sub.set_nanite_settings(m, ns, True); eal.save_loaded_asset(m); n += 1
    X.log("[leaves] %d of them keep their leaves" % n)
