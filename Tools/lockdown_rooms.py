"""lockdown_rooms.py - the shells of the first floor. quarters_rooms.py does the work; this tells it whose rooms, what they're made of, and what's part of the building."""
import math
import quarters_rooms as R, lockdown_plan as P
T = R.T
S = dict(hall=("l_slab", "l_olive", 1.5, "l_block", "q_concrete", None, 0), works=("l_slab", "l_olive", 1.5, "l_block", "a_shutter", None, 0), big=("l_slab", "a_shutter", 0, "a_shutter", "a_shutter", None, 0), set=("l_lawn", "l_ply", 0, "l_ply", "l_night", None, 0), behind=("q_boards", "l_ply", 0, "l_ply", "l_night", None, 0),
         office=("q_lino", "l_olive", 1.3, "l_block", "q_ceiling", "q_trim", .10), wash=("q_poolfloor", "a_tile", 2.4, "l_block", "q_plaster", None, 0), foam=("q_carpet", "l_foam", 0, "l_foam", "l_foam", None, 0), dark=("l_slab", "l_foam", 0, "l_foam", "l_night", None, 0), run=("q_concrete", "l_olive", 1.1, "l_block", "q_concrete", None, 0),
         gallery=("a_terrazzo", "q_white", 0, "q_white", "q_white", "q_trim", .14), porch=("q_wood", "q_wood", .95, "q_paper_b", "q_plaster", "q_trim", .16))
STYLE = dict(garden="set", backstage="behind", road="hall", exchange="office", control="office", quarantine="wash", shaft="dark", loft="run", barracks="works", numbers="foam", armoury="works", stores="works", turbine="big", lock="big", gallery="gallery", porch="porch", back_s="run")
def near_door(r, x, y, gap): return any(math.hypot(x - (a + c) / 2, y - (b + e) / 2) < gap for a, b, c, e in (hole(D) for D in DOORS if r in D[:2]))
def extra(r, s, w, d, h, rng):
    x0, y0 = P.ROOMS[r][:2]
    if r == "garden":                                                                   # what the sky hangs from
        for k in range(1, 7): s.box((w * k / 7, d / 2, h - .28), (.20, d - .12, .50), "l_girder", .5)
        for k in range(1, 4): s.box((w / 2, d * k / 4, h - .62), (w - .12, .14, .18), "l_girder", .5)
    if r == "backstage":
        for k in range(1, 13): s.box((w / 2, d * k / 13, h - .2), (w - .12, .14, .30), "l_girder", .5); s.box((w - T - .09, d * k / 13, h / 2), (.16, .20, h), "l_girder", .5)
        s.box((.42, d / 2, 5.2), (.05, d - .12, .05), "steel", .4)
    if r == "road":
        for x in (4, 10, 17, 22.8, 29, 38.6, 41.5): s.box((x, d / 2, h - .22), (.26, d - .12, .42), "l_girder", .5)
        for y, z, q in ((d - .42, 5.0, .34), (d - .86, 5.12, .16), (d - 1.10, 5.14, .10), (.40, 5.1, .20), (.68, 5.12, .12)): s.box((w / 2, y, z), (w - .12, q, q), "l_olive" if q > .3 else "steel", .6)
        for k in range(11): [s.box((2 + 4 * k, y, 5.32), (.05, 1.1, .05), "steel", .5) for y in (.6, d - .75)]
        for y in (.13, d - .13): s.box((w / 2, y, .10), (w - .12, .14, .20), "a_shutter", .7) if False else None
    if r in ("turbine", "lock"):                                                        # piers, and what the crane runs on
        n = int(w / 5.5)
        for k in range(n + 1):
            x = min(max(w * k / n, .3), w - .3)
            for y in (T + .22, d - T - .22):
                if not near_door(r, x0 + x, y0 + (0 if y < d / 2 else d), 1.9 if r == "turbine" else 3.7): s.box((x, y, h / 2), (.50, .44, h), "a_shutter", .5)
        for y in (.75, d - .75): s.box((w / 2, y, h - 3.0), (w - .12, .30, .50), "l_girder", .6)
    if r == "lock":
        for k in range(1, 6): s.box((w * k / 6, d / 2, h - .40), (.34, d - .12, .78), "l_girder", .5)
    if r in ("barracks", "armoury", "stores", "exchange", "control", "quarantine"):
        for y, z, q in ((d - .30, h - .26, .20), (d - .60, h - .20, .10)): s.box((w / 2, y, z), (w - .12, q, q), "l_olive" if q > .14 else "steel", .6)
        for k in range(1, max(2, int(w / 4))): s.box((w * k / max(2, int(w / 4)), d / 2, h - .11), (.20, d - .12, .20), "l_girder", .4) if r in ("barracks", "armoury", "stores") else None
    if r == "shaft":
        for z in (4., 8., 12.):
            for a, b, c, e in ((w / 2, .16, w - .12, .20), (w / 2, d - .16, w - .12, .20), (.16, d / 2, .20, d - .12), (w - .16, d / 2, .20, d - .12)): s.box((a, b, z), (c, e, .30), "l_girder", .5)
    if r == "gallery":
        for k in range(1, 4): s.box((w * k / 4, d / 2, h - .18), (.30, d - .12, .36), "q_white", .4)
        for k in range(1, 4): s.box((w / 2, d * k / 4, h - .14), (w - .12, .28, .28), "q_white", .4)
# the two holes that aren't between rooms
GATES = [("lock", "outside", P.OUT[2], .5), ("lock", "cargo", 6, .5)]
DOORS = list(P.DOORS) + GATES
def hole(D):
    if D[1] == "outside": return (P.OUT[0], P.OUT[1] - P.OUT[2] / 2, P.OUT[0], P.OUT[1] + P.OUT[2] / 2)
    if D[1] == "cargo": return (P.CARGO - 3, 22, P.CARGO + 3, 22)
    return P.hole(D)
def height(D): return 9. if D[1] == "outside" else 5.2 if D[1] == "cargo" else P.door_height(D)
R.NAME = "lockdown"; R.P = type("Plan", (), dict(ROOMS=P.ROOMS, DOORS=DOORS, hole=staticmethod(hole), door_height=staticmethod(height))); R.S = S; R.STYLE = STYLE; R.style = lambda r: S[STYLE[r]]; R.door_height = height; R.LIFTS = dict(garden=("w", P.LIFT_IN)); R.extra = extra; shell = R.shell
