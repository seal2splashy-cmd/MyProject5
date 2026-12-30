"""import_guns_ue59.py - run INSIDE the Unreal 5.9 editor:  py "Tools/import_guns_ue59.py" [Pump Revolver SMG Sawn Carbine Shell]

The guns Tools/build_guns_blender.py makes (Assets/Weapons/Guns: SM_AH_<Gun>_<Part>.fbx, T_AH_<Gun>_{D,N,ORM}.jpg) into
/Game/AnomalyHunter/Weapons/Guns. The parts of a gun share one material. AGun::SetUpModel puts them together on the next Play.
Same importers and the same PBR master as the melee weapons.
"""
import glob
import os
import sys

import unreal

_P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
_code = open(os.path.join(_P, "Tools", "import_melee_weapons_ue59.py"), encoding="utf-8").read()
exec(compile(_code[:_code.rindex("\nmain()")].replace('path = os.path.join(SRC, tname + ".png")', 'path = os.path.join(SRC, tname + ".jpg")'), "import_melee_weapons_ue59.py", "exec"))
MASTER = DST + "/Materials/M_AH_MeleePBR"
SRC = os.path.join(_P, "Assets", "Weapons", "Guns")
DST = "/Game/AnomalyHunter/Weapons/Guns"


def guns(which):
    folder(DST)
    parent = eal.load_asset(MASTER)
    for gun in which:
        parts = sorted(os.path.basename(f)[6:-4] for f in glob.glob(os.path.join(SRC, "SM_AH_%s_*.fbx" % gun)))
        if not parts:
            log("no %s yet" % gun)
            continue
        mi = instance(parent, gun, textures(gun))
        for name in parts:
            mesh = static_mesh(name)
            if mesh is None:
                unreal.log_error("[guns] %s: nothing came of it" % name)
                continue
            for i in range(len(mesh.get_editor_property("static_materials"))):
                mesh.set_material(i, mi)
            eal.save_loaded_asset(mesh)
        unreal.log("[guns] %s: %s" % (gun, ", ".join(parts)))
    unreal.log("[guns] done")


guns([a for a in sys.argv[1:] if a in ("Pump", "Revolver", "SMG", "Sawn", "Carbine", "Shell", "Case")] or ("Pump", "Revolver", "SMG", "Sawn", "Carbine", "Shell", "Case"))
