"""
archive_people_ue59.py - who's kept in the archive, inside the Unreal Editor 5.9.   py ".../archive_people_ue59.py" [looks]
Reads Saved/dev/archive (made by Tools/archive_people out of models that aren't in the repo) and makes /Game/AnomalyHunter/Characters/Archive.
Rawhead, the Caller and the Borrowed are on the MetaHumans' skeleton, so they walk with the husks' clips. Shuck and the Hush have their own.
"""
import os
import sys

import unreal as u

HERE = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools")
_text = open(os.path.join(HERE, "farm_people_ue59.py"), encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
F = {"__name__": "farm_people", "__file__": os.path.join(HERE, "farm_people_ue59.py")}
exec(compile(_text[:-len("main()")].replace("T_Bloom_", "T_Rawhead_").replace("[farm people]", "[archive people]").replace('"farm")', '"archive")').replace("Characters/Farm", "Characters/Archive").replace("SKM_AH_F_", "SKM_AH_A_").replace('("Flock", "Orchard") else', '("Shuck", "Hush") else'), F["__file__"], "exec"), F)
Q = F["Q"]
Q["WHO"] = {n: n for n in ("Shuck", "Rawhead", "Caller", "Borrowed", "Hush")}
# how dirty, how drained of colour, how wet
Q["STATE"] = {"Shuck": (.20, .10, .18), "Rawhead": (.40, .02, .22), "Caller": (.35, .06, .10), "Borrowed": (.40, .05, .06), "Hush": (.12, 0., .10)}
F["TONE"].update({"Hush": .80, "Caller": .9, "Borrowed": .9})
F["DST"] = Q["DST"]
F["SRC"] = Q["SRC"]
F["main"]()
