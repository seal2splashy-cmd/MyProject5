"""archive_rooms.py - the shells of the archive. quarters_rooms.py does the work; this tells it whose rooms, what they're made of, and what's part of the building."""
import math
import quarters_rooms as R, archive_plan as P
T = R.T
S = dict(office=("a_terrazzo", "a_tile", 1.35, "q_plaster", "q_ceiling", None, 0), stack=("a_terrazzo", "a_shutter", 0, "a_shutter", "a_shutter", None, 0), run=("q_concrete", "q_green", 1.1, "q_plaster", "q_concrete", None, 0), lift=("a_terrazzo", "f_hazard", .3, "a_shutter", "q_concrete", None, 0),
         works=("a_terrazzo", "a_tile", 1.95, "q_plaster", "q_concrete", None, 0), cell=("q_concrete", "a_shutter", 0, "a_shutter", "a_shutter", None, 0), farm=("q_wood", "q_wood", .92, "q_paper_a", "q_plaster", "q_trim", .16), theatre=("q_poolfloor", "q_kitchentile", 2.1, "q_plaster", "q_ceiling", None, 0), guard=("q_lino", "q_green", 1.2, "q_plaster", "q_ceiling", "q_trim", .10))
STYLE = dict(arrival="lift", depart="lift", register="office", reading="office", index="office", stack="stack", lane="cell", wood="cell", cage="cell", platform="cell", farmhouse="farm", theatre="theatre", guards="guard", feeding="works", weighing="works", back_n="run", back_s="run")
def near_door(r, x, y, gap): return any(math.hypot(x - (a + c) / 2, y - (b + e) / 2) < gap for a, b, c, e in (P.hole(D) for D in P.DOORS if r in D[:2]))
def extra(r, s, w, d, h, rng):
    x0, y0 = P.ROOMS[r][:2]
    if r == "stack":                                                                    # ribs between the vaults, and beams right across
        for k in range(21):
            x = 3 * k; x = min(max(x, T + .15), w - T - .15)
            for y in (T + .16, d - T - .16): s.box((x, y, h / 2), (.36, .32, h), "a_shutter", .5)
            if 0 < k < 20: s.box((x, d / 2, h - .35), (.36, d - .12, .70), "a_shutter", .6)
        for y in (3.4, 8.6): s.box((w / 2, y, h - .95), (w - .12, .16, .34), "steel", .7)                      # the crane's rails
    if r in ("lane", "wood", "cage"):
        for k in range(1, max(2, int(w / 4))): x = w * k / max(2, int(w / 4)); s.box((x, d / 2, h - .14), (.20, d - .12, .28), "steel", .6)
        s.box((w / 2, .5, h - .5), (w - .12, .05, .05), "steel", .5); s.box((w / 2, d - .5, h - .5), (w - .12, .05, .05), "steel", .5)
    if r == "farmhouse":                                                                # low beams; it was a real one
        for k in range(1, 8): s.box((w / 2, d * k / 8, h - .11), (w - .12, .16, .20), "q_boards", .7)
    if r in ("back_n", "back_s", "feeding", "weighing", "register"):
        for y, z, q in ((d - .30, h - .30, .22), (d - .62, h - .22, .12), (d - .82, h - .20, .08)):
            if r[:4] == "back": y = d - .20 - (d - y) * .5; z = h - .16; q *= .7
            s.box((w / 2, y, z), (w - .12, q, q), "q_green" if q > .14 else "steel", .6)
    if r in ("reading", "index", "register"):                                           # coffers
        for k in range(1, int(w / 3.5) + 1): x = w * k / (int(w / 3.5) + 1); s.box((x, d / 2, h - .15), (.24, d - .12, .30), "q_plaster", .5)
        for k in range(1, int(d / 4) + 1): y = d * k / (int(d / 4) + 1); s.box((w / 2, y, h - .12), (w - .12, .24, .24), "q_plaster", .5)
_door = P.door_height
def height(D):                                                                          # a vault's hole is as high as its door
    return _door(D)
R.NAME = "archive"; R.P = type("Plan", (), dict(ROOMS=P.ROOMS, DOORS=P.OPEN, hole=staticmethod(P.hole), door_height=staticmethod(height))); R.S = S; R.STYLE = STYLE; R.style = lambda r: S[STYLE[r]]; R.door_height = height; R.LIFTS = dict(arrival=("w", 36.), depart=("e", 36.)); R.extra = extra; shell = R.shell
