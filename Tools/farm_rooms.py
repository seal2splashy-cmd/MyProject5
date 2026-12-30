"""farm_rooms.py - the shells of the farm. quarters_rooms.py does the work; this tells it whose rooms, what they're made of, and what's part of the building."""
import math
import quarters_rooms as R, farm_plan as P
T = R.T
S = dict(dock=("f_resin", "f_hazard", .5, "f_panel", "f_panel", None, 0), wet=("f_resin", "f_white", 2.4, "f_panel", "f_panel", None, 0), hall=("f_resin", "f_panel", 0, "f_panel", "q_concrete", None, 0), tree=("f_resin", "q_concrete", 2.2, "f_panel", "q_concrete", None, 0),
         works=("q_concrete", "q_green", 1.3, "q_concrete", "q_concrete", None, 0), cold=("f_resin", "steel", 0, "steel", "steel", None, 0), office=("q_lino", "q_wood", .92, "q_plaster", "q_ceiling", "q_trim", .12), run=("q_concrete", "q_green", 1.1, "q_plaster", "q_concrete", None, 0))
STYLE = dict(arrival="dock", depart="dock", loading="dock", gallery="tree", nave="dock", wash="wet", butchery="wet", hanging="wet", cold="cold", hall_a="hall", hall_b="hall", hall_c="hall", hall_d="hall", atrium="tree", nitro="works", pump="works", compost="works", smoke="works", furnace="works", pens="works",
             control="office", rest="office", office="office", seeds="wet", tunnel_n="run", tunnel_s="run")
def near_door(r, x, y, gap): return any(math.hypot(x - (a + c) / 2, y - (b + e) / 2) < gap for a, b, c, e in (P.hole(D) for D in P.DOORS if r in D[:2]))
def extra(r, s, w, d, h, rng):
    x0, y0 = P.ROOMS[r][:2]
    if r.startswith("hall") or r == "atrium":                                          # steel frames: posts at the walls, a truss across
        n = int(w / 4)
        for k in range(1, n):
            x = w * k / n; m = "steel"
            for z in (h - .10, h - .62): s.box((x, d / 2, z), (.10, d - .12, .08), m, .5)
            for j in range(int(d / 1.0)):
                y = .5 + j; a, b = (y - .5, h - .58), (y + .5, h - .14)
                if j % 2: a, b = (a[0], b[1]), (b[0], a[1])
                L = math.hypot(b[0] - a[0], b[1] - a[1]); c, q = (b[0] - a[0]) / L, (b[1] - a[1]) / L; n0 = len(s.V)
                for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):                      # a diagonal, as a square bar
                    for (yy, zz) in (a, b): s.V.append(R.np.array((x + u * .02, yy - q * v * .02, zz + c * v * .02))); s.U.append((yy, zz)); s.C.append((.5, 0, 0))
                for u in range(4): i, j2 = n0 + u * 2, n0 + (u + 1) % 4 * 2; s.F.append([i, i + 1, j2 + 1, j2]); s.M.append(m)
            for y in (T + .09, d - T - .09):
                if not near_door(r, x0 + x, y0 + y, 2.7): s.box((x, y, h / 2), (.16, .16, h), m, .5); s.box((x, y, .5), (.24, .24, 1.0), "f_hazard", .5)
    if r in ("nitro", "pump", "compost", "tunnel_n", "tunnel_s", "furnace", "smoke"):                 # pipes along the ceiling, and down
        for y, z, q in ((d - .30, h - .30, .26), (d - .66, h - .22, .12), (d - .86, h - .20, .08)):
            if d > 1.5: s.box((w / 2, y, z), (w - .12, q, q), "q_green" if q > .2 else "steel", .6)
    if r in ("butchery", "cold", "hanging", "nave", "loading"):
        for k in range(1, max(2, int(w / 4))): x = w * k / max(2, int(w / 4)); s.box((x, d / 2, h - .11), (.12, d - .12, .20), "steel", .5)
    if r in ("butchery", "hanging", "wash", "pens", "cold"): s.box((w / 2, d / 2, .003), (w - 1.2, .22, .010), "f_grate", .8)          # where it all runs to
R.NAME = "farm"; R.P = P; R.S = S; R.STYLE = STYLE; R.style = lambda r: S[STYLE[r]]; R.door_height = P.door_height; R.LIFTS = dict(arrival=("w", 37.), depart=("e", 37.)); R.extra = extra; shell = R.shell
