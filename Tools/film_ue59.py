"""film_ue59.py - how it's all seen, put right in the maps there are without building them again. Inside the Unreal Editor 5.9:
    py ".../film_ue59.py" [floor ...]
The torch's beam from Assets/IES, and camera_ue59.py's film and air on each floor's own post process volume and fog."""
import importlib
import os
import sys

import unreal

X = unreal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import camera_ue59
importlib.reload(camera_ue59)
eal = X.EditorAssetLibrary
MAPS = dict(hospital="AH_Hospital_F1", quarters="AH_Quarters", farm="AH_Farm", archive="AH_Archive", lockdown="AH_Lockdown")
IES = "IES_AH_TacticalTorch"


def beam():
    t = X.AssetImportTask()
    for k, v in (("filename", os.path.join(X.Paths.convert_relative_path_to_full(X.Paths.project_dir()), "Assets", "IES", IES + ".ies")), ("destination_path", "/Game/Generated/Lighting"), ("destination_name", IES), ("automated", True),
                 ("replace_existing", True), ("save", True)):
        t.set_editor_property(k, v)
    X.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    a = eal.load_asset("/Game/Generated/Lighting/" + IES)
    eal.save_asset("/Game/Generated/Lighting/" + IES, only_if_is_dirty=False)
    X.log("[film] the torch's beam: %s" % (a.get_class().get_name() if a else "NOT THERE"))


def run(names=()):
    beam()
    les = X.get_editor_subsystem(X.LevelEditorSubsystem)
    for f in names or MAPS:
        if not eal.does_asset_exist("/Game/Maps/" + MAPS[f]):
            continue
        les.load_level("/Game/Maps/" + MAPS[f])
        n = 0
        for a in X.get_editor_subsystem(X.EditorActorSubsystem).get_all_level_actors():
            if isinstance(a, X.PostProcessVolume) and a.get_editor_property("unbound"):
                s = a.get_editor_property("settings")
                camera_ue59.film(s, f)
                a.set_editor_property("settings", s)
                n += 1
            elif isinstance(a, X.ExponentialHeightFog):
                camera_ue59.air(a.get_component_by_class(X.ExponentialHeightFogComponent), f)
        X.log("[film] %s: %d" % (f, n))
        les.save_current_level()


if __name__ in ("__main__", "x"):
    run(sys.argv[1:])
