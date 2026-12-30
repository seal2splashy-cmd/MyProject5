"""
lockdown_people_ue59.py - who's on the last floor, inside the Unreal Editor 5.9.   py ".../lockdown_people_ue59.py" [looks]
Reads Saved/dev/lockdown (made by Tools/lockdown_people out of models that aren't in the repo) and makes /Game/AnomalyHunter/Characters/Lockdown.
The Warden, the Visitors and the Lookers are on the MetaHumans' skeleton, so they walk with the husks' clips. The other four have their own.
"""
import os
import sys

import unreal as u

HERE = os.path.join(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()), "Tools")
_text = open(os.path.join(HERE, "farm_people_ue59.py"), encoding="utf-8").read().rstrip()
assert _text.endswith("main()")
F = {"__name__": "farm_people", "__file__": os.path.join(HERE, "farm_people_ue59.py")}
exec(compile(_text[:-len("main()")].replace("T_Bloom_", "T_Warden_").replace("[farm people]", "[lockdown people]").replace('"farm")', '"lockdown")').replace("Characters/Farm", "Characters/Lockdown").replace("SKM_AH_F_", "SKM_AH_L_").replace('("Flock", "Orchard") else', '("Omen", "Announcer", "Zero", "Behind") else'), F["__file__"], "exec"), F)
Q = F["Q"]
Q["WHO"] = {n: n for n in ("Warden", "Omen", "Announcer", "Zero", "Behind", "VisitorM", "VisitorW", "LookerM", "LookerW", "LookerE")}
# how dirty, how drained of colour, how wet
Q["STATE"] = {"Warden": (.45, .10, .10), "Omen": (.15, .05, 0.), "Announcer": (.25, .10, .08), "Zero": (.25, .04, .22), "Behind": (.30, .05, .20), "VisitorM": (.05, .12, .04), "VisitorW": (.05, .12, .04), "LookerM": (.45, .15, 0.), "LookerW": (.45, .15, 0.), "LookerE": (.45, .15, 0.)}
F["TONE"].update({"Omen": .62, "Warden": .80, "Announcer": .66, "VisitorM": .68, "VisitorW": .66})
F["DST"] = Q["DST"]
F["SRC"] = Q["SRC"]
F["main"]()
