"""how high a doorway of quarters_plan.py is. On its own because Blender's and Unreal's scripts both want it"""
import quarters_plan as P
def door_height(d):
    a, b, w, t = d
    return .6 if w == .6 else 1.08 if "crawl" in a + b else 2.05 if w < 1 else 2.12 if w < 3 else min(P.ROOMS[a][4], P.ROOMS[b][4], 3.0) - .1
