"""
build_photoreal_expansion_ue59.py - run INSIDE the Unreal Editor 5.9 with /Game/Maps/AH_A07_Photoreal open,
AFTER Tools/build_photoreal_a07_ue59.py + Tools/dress_photoreal_a07_ue59.py (they build and dress the expansion's
ground-floor rooms with the rest) and BEFORE Tools/build_photoreal_exterior_ue59.py +
Tools/setup_realistic_lighting_ue59.py.

The A-07 expansion's other levels and its gameplay (layout: Tools/a07_expansion_layout.py, Docs/A07_EXPANSION.md):
  UPPER FLOOR (z 385)   upper hall, control room (windows over the chamber), upper office - shell + dressing made
                        by the SAME code as the ground floor (ShellPlan + Dress on the level's own zone table and
                        wall records), lifted to z 385
  SUB-LEVEL (z -384)    landing, pump room, flooded service tunnel, sump, crawlway (150 cm: crouch), the cache -
                        the same way, lowered to z -384 (ceilings 4 cm deeper: nothing touches the terrain at -2)
  the pump access floor with the stairwell, the stair down (treads, stringers, rails, walkable ramp collision),
  guard rails round the well, the chamber's south catwalk carried on east + up 5 steps to the upper floor landing,
  water in the flooded rooms, the crawlway's low ceiling
  gameplay: the expansion's doors (AAHDoor), pickups, the four enemies (sparse: ambush / crawler / stalker / yard),
  the loading yard's gate controller (the last mission step), NavMesh bounds for the sub-level + the yard

Idempotent: a re-run deletes ONLY actors tagged AH_Photoreal_Expansion and rebuilds them (seeded: same result).
Labels PR_<Area>_<Piece>_<n> / EXP_*, Outliner folder Photoreal/<Area>/..., tags AH_Photoreal + AH_Photoreal_Expansion.
NOT saved: look around, then the exterior + lighting scripts, P (NavMesh), PIE, Ctrl+S.
Tools/plan_photoreal_a07.py runs plan_all() outside Unreal and draws Docs/Preview/a07_expansion_plan.png.
"""

import math
import os
import sys

import unreal


def _tools_dir():
    try:
        return os.path.dirname(os.path.abspath(__file__))
    except NameError:
        return os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools")


if _tools_dir() not in sys.path:
    sys.path.insert(0, _tools_dir())
import a07_expansion_layout as XL  # noqa: E402
import build_photoreal_a07_ue59 as B  # noqa: E402
import dress_photoreal_a07_ue59 as D  # noqa: E402

TAG = "[PhotoA07 Exp]"
EXP_TAG = "AH_Photoreal_Expansion"
REMOVE_LABELS = ("A07K_CatwalkS_RailEnd_Steel",)     # the old end rail: the catwalk carries on now
SHIFT = {"upper": XL.UPPER_Z, "sub": XL.SUB_Z}
SUB_CEILING_DROP = 4.0
CRAWL_H = 150.0
HUSK = "/Script/MyProject5.Enemy"
ROGUE = "/Script/MyProject5.SmartEnemy"
CAPSULE_Z = 92.0


def log(msg):
    unreal.log("%s %s" % (TAG, msg))


def warn(msg):
    unreal.log_warning("%s %s" % (TAG, msg))


# ============================================================================ one level = the ground-floor code
def zones7(level):
    zs = XL.UPPER_ZONES if level == "upper" else XL.SUB_ZONES
    return [(z[0], z[1], z[2], z[3], z[4], 1, z[5]) for z in zs]


def _rec(label, axis, line, a, b, z0, z1, t=XL.WALL_T):
    lo, hi = B._box(axis, line, a, b, z0, z1, t)
    return B.record(label, "StaticMeshActor", "Expansion/Blockout", [], B.CUBE, lo, hi)


def level_records(level):
    """Blockout-style wall records (floor-local z) for a level + its door records."""
    walls = XL.UPPER_WALLS if level == "upper" else XL.SUB_WALLS
    recs = []
    for i, (axis, line, a, b, openings) in enumerate(walls):
        cuts = sorted(openings)
        t = a
        for k, (u, v, kind) in enumerate(cuts):
            if u - t > 0.5:
                recs.append(_rec("EXPL_%s_%02d_%d" % (level, i, k), axis, line, t, u, 0.0, XL.WALL_H))
            if kind == "window":
                recs.append(_rec("EXPL_%s_%02d_%d_Sill" % (level, i, k), axis, line, u, v, 0.0, 95.0))
            elif kind == "door":
                recs.append(_rec("EXPL_%s_%02d_%d_Hdr" % (level, i, k), axis, line, u, v, 246.0, XL.WALL_H, XL.WALL_T + 4.0))
            elif kind == "pass":
                recs.append(_rec("EXPL_%s_%02d_%d_Hdr" % (level, i, k), axis, line, u, v, 280.0, XL.WALL_H, XL.WALL_T + 4.0))
            elif kind == "low":
                recs.append(_rec("EXPL_%s_%02d_%d_Hdr" % (level, i, k), axis, line, u, v, CRAWL_H, XL.WALL_H, XL.WALL_T + 4.0))
            t = v
        if b - t > 0.5:
            recs.append(_rec("EXPL_%s_%02d_end" % (level, i), axis, line, t, b, 0.0, XL.WALL_H))
    z_level = SHIFT[level]
    for d in XL.DOORS:
        label, x, y, z, yaw, w, h = d[:7]
        if abs(z - z_level) > 1.0:
            continue
        half_w, half_d = w * 0.5 + 14.0, 110.0
        if abs(yaw - 90.0) < 1.0:
            lo, hi = [x - half_w, y - half_d, 0.0], [x + half_w, y + half_d, h + 8.0]
        else:
            lo, hi = [x - half_d, y - half_w, 0.0], [x + half_d, y + half_w, h + 8.0]
        recs.append(B.record(label, "AHDoor", "Expansion", [], "", lo, hi, yaw=float(yaw), loc=(x, y, 0.0)))
    return recs


class LevelDress(D.Dress):
    """The ground floor's dressing on another level: only the expansion's own set pieces."""

    def rooms(self):
        self.expansion_rooms({z[0]: z for z in B.ZONES})


def plan_level(level):
    saved = (B.ZONES, B.ROUTE, B.EXTRA_ROUTES, B.EXPANSION)
    try:
        B.ZONES = zones7(level)
        B.ROUTE = [(0.0, 0.0), (0.0, 0.0)]
        B.EXTRA_ROUTES = [list(r) for r in (LEVEL_ROUTES[level])]
        B.EXPANSION = False                 # the level's records are final; no ground cuts / catwalk rule
        if not B.KIT.paths:
            B.KIT.index()
        shell = B.ShellPlan(level_records(level))
        shell.build()
        shell.notes = [n for n in shell.notes if "Catwalk" not in n]
        dress = LevelDress(shell.records, shell)
        dress.build()
    finally:
        B.ZONES, B.ROUTE, B.EXTRA_ROUTES, B.EXPANSION = saved
    dz = SHIFT[level]
    pieces = []
    crawl = next(z for z in XL.SUB_ZONES if z[0] == "Crawlway") if level == "sub" else None
    for p in shell.pieces + dress.pieces:
        x, y, z = p["loc"]
        extra = 0.0
        if level == "sub" and p["kind"] == "ceiling":
            extra = -SUB_CEILING_DROP
            if p["area"] == "Crawlway":
                extra -= (B.LAYER_TOP - 16.0) - CRAWL_H         # the crawlway's ceiling down to 150 cm
            if p["area"] == "SubLanding":
                continue                                        # laid by hand round the stairwell
        if crawl and p["area"] == "Crawlway" and p["kind"] == "dress" and z > CRAWL_H - 5.0:
            continue                                            # fixtures above the low ceiling
        if level == "sub" and p["area"] == "SubLanding" and p["kind"] == "dress" and z > 250.0 \
                and XL.STAIRWELL[0] - 20 <= x <= XL.STAIRWELL[1] + 20 and XL.STAIRWELL[2] - 20 <= y <= XL.STAIRWELL[3] + 20:
            continue                                            # ceiling stuff where the stairwell is open
        q = dict(p)
        q["loc"] = (x, y, z + dz + extra)
        q["tags"] = list(p.get("tags") or [])
        pieces.append(q)
    return pieces, shell, dress


LEVEL_ROUTES = {
    "upper": [[(11120, -1420), (11400, -1420), (11750, -1420), (11750, -800), (11750, -1420), (12750, -1420),
               (12750, -800)]],
    "sub": [[(13000, -2540), (12700, -2540), (12700, -2050), (11650, -2050), (11650, -2400), (9400, -2400),
             (8000, -2400), (8000, -2000)], [(9400, -2400), (9400, -1300)]],
}


# ============================================================================ hand-built pieces
class Hand(object):
    def __init__(self):
        self.pieces = []
        self.label = B.Labeller()
        self.plan = B.ShellPlan([])          # for blocker()
        self.plan.label = self.label

    def zone(self, name):
        for z in B.ZONES + zones7("upper") + zones7("sub"):
            if z[0] == name:
                return z
        return (name, 0, 0, 0, 0, 1, "plant")

    def add(self, area, name, mesh, centre, yaw=0.0, scale=(1.0, 1.0, 1.0), mats=None, collide=False, roll=0.0,
            pitch=0.0, kind="exp", **kw):
        loc = B.place_centred(mesh, centre, yaw, scale, roll=roll, pitch=pitch, **kw)
        if loc is None:
            return None
        p = B.piece(kind, area, self.label(area, name), mesh, loc, (roll, pitch, yaw), scale, mats, collide, "Expansion")
        self.pieces.append(p)
        return p

    def block(self, area, centre, size, yaw=0.0, name="Collision", roll=0.0, pitch=0.0):
        before = len(self.plan.pieces)
        self.plan.blocker(self.zone(area), centre, size, yaw, name, roll=roll, pitch=pitch)
        for p in self.plan.pieces[before:]:
            p["sub"] = "Expansion"
            self.pieces.append(p)
        del self.plan.pieces[before:]

    def floor_tiles(self, area, rect, z_origin, mats=None):
        x0, x1, y0, y1 = rect
        nx, ny = max(1, int(round((x1 - x0) / 512.0))), max(1, int(round((y1 - y0) / 512.0)))
        cw, ch = (x1 - x0) / float(nx), (y1 - y0) / float(ny)
        for i in range(nx):
            for j in range(ny):
                cx, cy = x0 + (i + 0.5) * cw, y0 + (j + 0.5) * ch
                sx, sy = (cw + 2 * B.OVERLAP) / 512.0, (ch + 2 * B.OVERLAP) / 512.0
                dz = -0.15 * ((i % 2) + 2 * (j % 2))
                loc = B.place_centred("SM_Floor_01", (cx, cy), 0.0, (sx, sy, 1.0), z_origin=z_origin + dz)
                if loc:
                    self.pieces.append(B.piece("floor", area, self.label(area, "Floor"), "SM_Floor_01", loc,
                                               (0.0, 0.0, 0.0), (sx, sy, 1.0),
                                               mats or [B.MAT["floor_b"], B.MAT["floor_a"], B.MAT["floor_a"]], True,
                                               "Expansion"))

    def ceiling_tiles(self, area, rect, z_origin):
        x0, x1, y0, y1 = rect
        nx, ny = max(1, int(round((x1 - x0) / 512.0))), max(1, int(round((y1 - y0) / 512.0)))
        cw, ch = (x1 - x0) / float(nx), (y1 - y0) / float(ny)
        for i in range(nx):
            for j in range(ny):
                cx, cy = x0 + (i + 0.5) * cw, y0 + (j + 0.5) * ch
                sx, sy = (cw + 2 * B.OVERLAP) / 512.0, (ch + 2 * B.OVERLAP) / 512.0
                loc = B.place_centred("SM_Ceiling_01", (cx, cy), 0.0, (sx, sy, 1.0), z_origin=z_origin)
                if loc:
                    self.pieces.append(B.piece("ceiling", area, self.label(area, "Ceiling"), "SM_Ceiling_01", loc,
                                               (0.0, 0.0, 0.0), (sx, sy, 1.0), [B.MAT["ceiling_concrete"]], True,
                                               "Expansion"))

    def rail_run(self, area, p0, p1, z0, z1, posts=True):
        """A pipe handrail (top + knee rail, stanchions) from p0 to p1, bottom z0 -> z1 at the ends (sloped
        on a stair), with an invisible 110 cm wall under it you can't fall through."""
        pipe = "SM_Ind_Set_Pipe_Metal_Mod_01_F"
        dx, dy = p1[0] - p0[0], p1[1] - p0[1]
        L = math.hypot(dx, dy)
        yaw = math.degrees(math.atan2(dy, dx))
        slope = math.degrees(math.atan2(z1 - z0, L))
        length = math.hypot(L, z1 - z0)
        mx, my = (p0[0] + p1[0]) * 0.5, (p0[1] + p1[1]) * 0.5
        mz = (z0 + z1) * 0.5
        for h in (B.CW_RAIL_H - 6.0, B.CW_RAIL_H * 0.5):
            self.add(area, "Rail", pipe, (mx, my, mz + h), yaw, ((length + 2.0) / 100.0, 1.0, 1.0), [B.MAT["pipe_b"]],
                     pitch=slope)
        if posts:
            n = max(1, int(L // 150.0))
            for k in range(n + 1):
                f = k / float(n)
                self.add(area, "Stanchion", pipe, (p0[0] + dx * f, p0[1] + dy * f, z0 + (z1 - z0) * f + B.CW_RAIL_H * 0.5),
                         yaw, (B.CW_RAIL_H / 100.0, 1.0, 1.0), [B.MAT["pipe_b"]], pitch=90.0)
        self.block(area, (mx, my, mz + 55.0), (length + 4.0, 8.0, 110.0), yaw, "RailCollision", pitch=slope)


def plan_hand():
    h = Hand()
    steel = [B.MAT["beam_rust"]]
    beam = "SM_Ind_Con_Supplies_Beam_Metal_Rusty_02_A"
    sheet = "SM_Urb_Road_Sheet_Metal_Rusty_03"

    # ---- pump access floor (z 0) round the stairwell + the sub landing's ceiling under it
    wx0, wx1, wy0, wy1 = XL.STAIRWELL
    pa = next(z for z in XL.GROUND_ZONES if z[0] == "PumpAccess")
    rects = [(pa[1], wx0, pa[3], pa[4]), (wx0, pa[2], wy1, pa[4]), (wx0, pa[2], pa[3], wy0)]
    for r in rects:
        if r[1] - r[0] > 5 and r[3] - r[2] > 5:
            h.floor_tiles("PumpAccess", r, B.ORIGIN_Z)
            h.ceiling_tiles("SubLanding", r, B.ORIGIN_Z + XL.SUB_Z - SUB_CEILING_DROP)
    # guard rails round the well at the ground floor (west side + the south end)
    h.rail_run("PumpAccess", (wx0 + 4, wy1), (wx0 + 4, wy0 + 4), 0.0, 0.0)
    h.rail_run("PumpAccess", (wx0 + 4, wy0 + 4), (wx1 - 14, wy0 + 4), 0.0, 0.0)

    # ---- the stair: PumpAccess z 0 at y_top down to the sub landing at y_bottom
    st = XL.STAIR
    x0, x1, yt, yb = st["x0"], st["x1"], st["y_top"], st["y_bottom"]
    rise = -XL.SUB_Z
    run = yt - yb
    n = 23
    for k in range(n):
        y = yt - (k + 0.5) * run / n
        top = -(k + 1) * rise / n
        h.add("SubLanding", "StairTread", sheet, (0.5 * (x0 + x1), y), 0.0,
              ((x1 - x0 - 6.0) / 186.0, (run / n + 4.0) / 308.0, 1.0), top_z=top + 1.0)
    slope = math.degrees(math.atan2(rise, run))
    length = math.hypot(rise, run)
    for s in (x0 + 4.0, x1 - 4.0):
        for half in (0, 1):
            f = half * 0.5 + 0.25
            h.add("SubLanding", "StairStringer", beam, (s, yt - f * run, -f * rise - 14.0), -90.0,
                  ((length * 0.5 + 2.0) / 307.0, 1.0, 1.0), steel, pitch=-slope)
    # walkable ramp under the treads (the treads have no reliable collision)
    h.block("SubLanding", (0.5 * (x0 + x1), 0.5 * (yt + yb), -rise * 0.5 - 6.0), (length + 30.0, x1 - x0, 10.0), 90.0,
            "StairRamp", pitch=slope)
    # handrail on the open (west) side, all the way down
    h.rail_run("SubLanding", (x0 - 6.0, yt), (x0 - 6.0, yb), 0.0, -rise, posts=True)

    # ---- the chamber's south catwalk carried on east, 5 steps up, the landing at the east wall
    c = XL.CATWALK_EXT
    cy = 0.5 * (c["y0"] + c["y1"])
    top = c["deck_z"]
    L = c["x1"] - c["x0"]
    nseg = max(1, int(math.ceil(L / 300.0)))
    seg = L / nseg
    for i in range(nseg):
        cx = c["x0"] + (i + 0.5) * seg
        h.add("Chamber", "CatwalkDeck", sheet, (cx, cy), 90.0, (B.CW_DECK_W / 186.0, (seg + 2.0) / 308.0, 1.0),
              top_z=top + 0.2 * (i % 2))
        for s in (-1, 1):
            h.add("Chamber", "CatwalkStringer", beam, (cx, cy + s * 46.0, top - 17.0), 0.0, ((seg + 2.0) / 307.0, 1.0, 1.0),
                  steel)
    for k in range(nseg + 1):
        px = c["x0"] + 6.0 + k * (L - 12.0) / nseg
        for s in (-1, 1):
            h.add("Chamber", "CatwalkPost", beam, (px, cy + s * 46.0, (top - 29.0) * 0.5), 0.0,
                  ((top - 29.0) / 307.0, 1.0, 1.0), steel, pitch=90.0)
    h.block("Chamber", (c["x0"] + L * 0.5, cy, top - 6.0), (L + 2.0, c["y1"] - c["y0"], 12.0), 0.0, "CatwalkDeck")
    for s in (c["y0"] - 3.0, c["y1"] + 3.0):
        h.rail_run("Chamber", (c["x0"], s), (c["x1"], s), top, top, posts=True)
    # steps up to the landing
    sx0, sx1 = c["x1"], c["steps_x1"]
    up = XL.UPPER_Z - top
    nst = 5
    for k in range(nst):
        x = sx0 + (k + 0.5) * (sx1 - sx0) / nst
        h.add("Chamber", "CatwalkTread", sheet, (x, cy), 90.0, ((B.CW_DECK_W - 10.0) / 186.0, ((sx1 - sx0) / nst + 4.0) / 308.0, 1.0),
              top_z=top + (k + 1) * up / nst)
    sl = math.degrees(math.atan2(up, sx1 - sx0))
    h.block("Chamber", ((sx0 + sx1) * 0.5, cy, top + up * 0.5 - 6.0), (math.hypot(up, sx1 - sx0) + 20.0, c["y1"] - c["y0"], 10.0),
            0.0, "CatwalkSteps", pitch=sl)
    for s in (c["y0"] - 3.0, c["y1"] + 3.0):
        h.rail_run("Chamber", (sx0, s), (sx1, s), top, XL.UPPER_Z, posts=False)
    # the landing at z 385 against the east wall
    lx0, lx1, ly0, ly1 = c["landing"]
    nl = max(1, int(math.ceil((ly1 - ly0) / 300.0)))
    for i in range(nl):
        y = ly0 + (i + 0.5) * (ly1 - ly0) / nl
        h.add("Chamber", "LandingDeck", sheet, ((lx0 + lx1) * 0.5, y), 0.0,
              ((lx1 - lx0) / 186.0, ((ly1 - ly0) / nl + 2.0) / 308.0, 1.0), top_z=XL.UPPER_Z + 0.2 * (i % 2))
    h.block("Chamber", ((lx0 + lx1) * 0.5, (ly0 + ly1) * 0.5, XL.UPPER_Z - 6.0), (lx1 - lx0, ly1 - ly0, 12.0), 0.0, "LandingDeck")
    for (x, y) in ((lx0 + 6, ly0 + 6), (lx0 + 6, ly1 - 6), (lx1 - 8, ly1 - 6)):
        h.add("Chamber", "LandingPost", beam, (x, y, (XL.UPPER_Z - 29.0) * 0.5), 0.0, ((XL.UPPER_Z - 29.0) / 307.0, 1.0, 1.0),
              steel, pitch=90.0)
    h.rail_run("Chamber", (lx0 - 3.0, c["y1"] + 3.0), (lx0 - 3.0, ly1), XL.UPPER_Z, XL.UPPER_Z)
    h.rail_run("Chamber", (lx0 - 3.0, ly1 + 3.0), (lx1 - 2.0, ly1 + 3.0), XL.UPPER_Z, XL.UPPER_Z, posts=False)
    h.rail_run("Chamber", (lx0, ly0 - 3.0), (lx1 - 2.0, ly0 - 3.0), XL.UPPER_Z, XL.UPPER_Z, posts=False)

    # ---- water in the flooded rooms (no collision: you wade)
    for z in XL.SUB_ZONES:
        if not z[7]:
            continue
        sx, sy = (z[2] - z[1]) / 100.0, (z[4] - z[3]) / 100.0
        h.add(z[0], "FloodWater", "SM_Water_M_01", ((z[1] + z[2]) * 0.5, (z[3] + z[4]) * 0.5, XL.SUB_WATER_Z), 0.0,
              (sx, sy, 1.0), [D.MAT["water"]])
    return h.pieces


# ============================================================================ gameplay
def plan_gameplay():
    out = {"doors": [], "pickups": [], "enemies": [], "evac": None, "nav": []}
    for d in XL.DOORS:
        label, x, y, z, yaw, w, hgt, double, locked, tags = d
        out["doors"].append({"label": label, "loc": (x, y, z), "yaw": yaw, "width": w, "height": hgt, "double": double,
                             "locked": locked, "tags": tags})
    for label, kind, x, y, z in XL.PICKUPS:
        out["pickups"].append({"label": label, "kind": kind, "loc": (x, y, z)})
    roles = {
        # ambush: facing the shower wall, dead still; wakes when you're close AND it can see you (your torch
        # on it), or at a loud noise; the jolt, then the charge
        "ambush": {"dormant": True, "wake_radius": 380.0, "wake_needs_sight": True, "wake_noise_loudness": 0.45,
                   "scream_time": 1.2, "charge_speed_scale": 1.45, "move_speed": 400.0},
        # crawler: face down in the sump water; you walk past it in the tunnel, it gets up behind you
        "crawler": {"dormant": True, "lying": True, "wake_radius": 520.0, "wake_needs_sight": False,
                    "wake_noise_loudness": 0.3, "scream_time": 2.6, "charge_speed_scale": 1.2, "move_speed": 360.0},
        # stalker: at the control room window watching the chamber; looked at, it backs off and hunts you
        "stalker": {"dormant": True, "stare_while_dormant": True, "retreat_when_watched": 0.45,
                    "retreat_point": (13050.0, -1420.0, XL.UPPER_Z + CAPSULE_Z), "wake_radius": 420.0,
                    "wake_needs_sight": True, "wake_noise_loudness": 0.6, "scream_time": 0.0, "move_speed": 430.0},
        # yard: in the treeline; the extraction signal wakes it
        "yard": {"dormant": True, "wake_event": "Extraction", "wake_radius": 700.0, "wake_needs_sight": True,
                 "wake_noise_loudness": 0.7, "scream_time": 1.2, "charge_speed_scale": 1.5, "move_speed": 420.0},
    }
    for label, kind, x, y, z, yaw, role in XL.ENEMIES:
        out["enemies"].append({"label": label, "cls": HUSK if kind == "husk" else ROGUE,
                               "profile": "Husk" if kind == "husk" else "RogueOperator",
                               "loc": (x, y, z + CAPSULE_Z), "yaw": yaw, "role": role, "props": roles[role]})
    out["evac"] = {"label": "EXP_EvacuateGate", "loc": (XL.EVAC_POINT[0], XL.EVAC_POINT[1], 0.0), "yaw": 0.0}
    out["nav"] = [("EXP_NavBounds_SubLevel", (10400.0, -1750.0, XL.SUB_Z + 150.0), (3200.0, 1000.0, 260.0)),
                  ("EXP_NavBounds_Yard", (17000.0, -900.0, 100.0), (1800.0, 2000.0, 400.0))]
    return out


def plan_all():
    """Every piece the expansion places (pure: also run by the plan script outside Unreal)."""
    if not B.KIT.paths:
        B.KIT.index()
    pieces = []
    notes = []
    for level in ("upper", "sub"):
        p, shell, dress = plan_level(level)
        pieces += p
        notes += ["%s: %s" % (level, n) for n in shell.notes + dress.notes]
    pieces += plan_hand()
    return pieces, plan_gameplay(), notes


# ============================================================================ editor side
def set_props(actor, props):
    for k, v in props.items():
        if isinstance(v, tuple):
            v = unreal.Vector(*v)
        elif k == "wake_event":
            v = unreal.Name(v)
        ok = False
        for name in (k, "b_" + k):
            try:
                actor.set_editor_property(name, v)
                ok = True
                break
            except Exception:
                continue
        if not ok:
            warn("%s: couldn't set %s" % (actor.get_actor_label(), k))


def spawn_gameplay(g, actors_sub):
    made = 0
    door_cls = unreal.load_class(None, "/Script/MyProject5.AHDoor")
    pickup_cls = unreal.load_class(None, "/Script/MyProject5.AHPickup")
    point_cls = unreal.load_class(None, "/Script/MyProject5.FacilityInteractionPoint")
    kinds = {"Mag": "MAGAZINE", "Bandage": "BANDAGE", "Battery": "BATTERY"}

    def tag_and_folder(a, label, folder, tags=()):
        a.set_actor_label(label)
        a.set_folder_path(unreal.Name("Photoreal/Expansion/" + folder))
        B.add_tag_list(a, [B.PR_TAG, EXP_TAG] + list(tags))

    for d in g["doors"]:
        a = actors_sub.spawn_actor_from_class(door_cls, unreal.Vector(*d["loc"]), unreal.Rotator(0.0, 0.0, d["yaw"]))
        if a is None:
            continue
        set_props(a, {"width": float(d["width"]), "height": float(d["height"]), "double_door": d["double"],
                      "locked": d["locked"]})
        tag_and_folder(a, d["label"], "Doors", d["tags"])
        made += 1
    enum = getattr(unreal, "AHPickupType", None)
    for p in g["pickups"]:
        a = actors_sub.spawn_actor_from_class(pickup_cls, unreal.Vector(*p["loc"]), unreal.Rotator(0.0, 0.0, 37.0 * made))
        if a is None:
            continue
        if enum is not None:
            set_props(a, {"type": getattr(enum, kinds[p["kind"]])})
        tag_and_folder(a, p["label"], "Pickups")
        made += 1
    for e in g["enemies"]:
        cls = unreal.load_class(None, e["cls"])
        a = actors_sub.spawn_actor_from_class(cls, unreal.Vector(*e["loc"]), unreal.Rotator(0.0, 0.0, e["yaw"])) if cls else None
        if a is None:
            warn("couldn't spawn %s (%s) - build the C++ first" % (e["label"], e["cls"]))
            continue
        set_props(a, e["props"])              # the body is Auto: Enemy -> Husk, SmartEnemy -> RogueOperator
        tag_and_folder(a, e["label"], "Enemies", ["AH_Stinger"])
        made += 1
    ev = g["evac"]
    if point_cls is not None:
        a = actors_sub.spawn_actor_from_class(point_cls, unreal.Vector(*ev["loc"]), unreal.Rotator(0.0, 0.0, ev["yaw"]))
        if a is not None:
            act = getattr(getattr(unreal, "FacilityAction", None), "EVACUATE", None)
            if act is None:
                warn("FacilityAction.EVACUATE missing - build the C++ first; the gate controller is placed without it")
            else:
                set_props(a, {"action": act})
            tag_and_folder(a, ev["label"], "Mission")
            made += 1
    for label, c, half in g["nav"]:
        a = actors_sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(*c))
        if a is None:
            continue
        a.set_actor_scale3d(unreal.Vector(half[0] / 100.0, half[1] / 100.0, half[2] / 100.0))
        tag_and_folder(a, label, "Nav")
        made += 1
    return made


def main():
    actors_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world is None or world.get_name() != B.DST_NAME:
        unreal.log_error("%s open %s first - you have %s" % (TAG, B.DST_MAP, world.get_name() if world else "none"))
        return None
    B.KIT.index()
    removed = B.delete_tagged(actors_sub, EXP_TAG)
    if removed:
        log("re-run: removed %d expansion actors from the last run" % removed)
    for a in list(actors_sub.get_all_level_actors()):
        if a is not None and B.label_of(a) in REMOVE_LABELS:
            actors_sub.destroy_actor(a)
    pieces, g, notes = plan_all()
    for n in notes:
        warn(n)
    # structural pieces whose mesh has no simple collision get an invisible blocker (as the shell does)
    saved = B.ZONES
    B.ZONES = B.ZONES + zones7("upper") + zones7("sub")
    try:
        bplan = B.ShellPlan([])
        bplan.label = B.Labeller()
        for p in list(pieces):
            if p["kind"] in ("wall", "floor", "ceiling", "pillar") and p["collide"]:
                mesh = B.load_mesh(p["mesh"])
                if mesh is not None and not B.has_simple_collision(p["mesh"], mesh):
                    B.collision_blocker_for(p, bplan)
        for q in bplan.pieces:
            q["sub"] = "Expansion"
        pieces = pieces + bplan.pieces
        log("%d collision blockers for structure without simple collision" % len(bplan.pieces))
    finally:
        B.ZONES = saved
    spawned = 0
    with unreal.ScopedSlowTask(len(pieces), "A-07 expansion") as task:
        task.make_dialog(True)
        for p in pieces:
            if task.should_cancel():
                break
            task.enter_progress_frame(1)
            q = dict(p)
            cls = q.get("cls")
            if isinstance(cls, str):
                if cls.startswith("bp:"):
                    c = unreal.EditorAssetLibrary.load_blueprint_class(cls[3:])
                    if c is None:
                        continue
                    q["cls"] = c
                else:
                    q["cls"] = getattr(unreal, cls)
            a = B.spawn_piece(q, actors_sub, q.get("sub") or "Expansion", [B.PR_TAG, EXP_TAG])
            if a is not None:
                D.configure(a, p)
                spawned += 1
    made = spawn_gameplay(g, actors_sub)
    D.set_door_look(actors_sub)
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    log("expansion: %d pieces (upper floor, sub-level, stairs, catwalk, water) + %d gameplay actors. Next: "
        "py Tools/build_photoreal_exterior_ue59.py, py Tools/setup_realistic_lighting_ue59.py, P, PIE, Ctrl+S"
        % (spawned, made))
    return pieces


if __name__ == "__main__" and "STUB" not in dir(unreal):
    main()
