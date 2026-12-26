"""
plan_photoreal_exterior.py - runs OUTSIDE Unreal (python3 + numpy + Pillow).

Runs the layout code of Tools/build_photoreal_exterior_ue59.py (facade, roof, dressing, canopy, clearing, road,
fence, forest scatter, decals, mist) against a stand-in `unreal` module, with the kit's real bounds (built into
the script, from the 5.9 asset inventory) and the terrain from Tools/gen_forest_terrain.py, checks it, and draws
Docs/Preview/photoreal_exterior_plan.png:

  left:  the whole 300 x 300 m terrain - hill-shaded height, the blend mask (grey = gravel, dark brown = mud,
         green = moss), the building, path (orange) + road (white) centre lines, every tree (dark green = near band:
         animated + trunk collider, olive = far band), rocks (grey), fence (black), mist (pale blue), PlayerStart (red)
  right: the play space at 4x - facade pieces (black = wall, cyan = boarded window, red = opening + reveal,
         grey = roof), props, decals (faint), puddles (blue), lights (yellow), the 2.5 m walk corridors (pale band)

Checks (exit code 1 if one fails): no trunk inside a walk corridor, no trunk within 4 m of the building, the
fence leaves the path + road open, the ground under the PlayerStart is within 5 cm of z 0, the actor count.

    python3 Tools/plan_photoreal_exterior.py [--out Docs/Preview/photoreal_exterior_plan.png]
"""

import argparse
import math
import os
import sys
import types

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def stub_unreal():
    u = types.ModuleType("unreal")
    u.log = lambda m: None
    u.log_warning = lambda m: print("warning:", m)
    u.log_error = lambda m: print("error:", m)
    sys.modules["unreal"] = u
    return u


stub_unreal()
sys.path.insert(0, HERE)
import build_photoreal_exterior_ue59 as ext  # noqa: E402
import gen_forest_terrain as gen  # noqa: E402

# Stand-ins for what the editor finds at runtime. Megaplants Norway Spruce A-D: sizes are a guess here (the
# editor reads the real bounds); dead branches / twigs from the library's Instances folder.
FAKE_TREES = [
    {"name": "Tree_Norway_Spruce_01_A", "cls": "skeletal", "height": 2900.0, "radius": 420.0},
    {"name": "Tree_Norway_Spruce_01_B", "cls": "skeletal", "height": 2300.0, "radius": 360.0},
    {"name": "Tree_Norway_Spruce_01_C", "cls": "skeletal", "height": 1400.0, "radius": 260.0},
    {"name": "Tree_Norway_Spruce_01_D", "cls": "skeletal", "height": 900.0, "radius": 190.0},
]
FAKE_BOUNDS = {
    "Branch_Norway_Spruce_Dead_01": ((-20.0, -20.0, 0.0), (20.0, 20.0, 420.0)),
    "Branch_Norway_Spruce_Dead_02": ((-15.0, -15.0, 0.0), (15.0, 15.0, 260.0)),
    "Branch_Norway_Spruce_Dead_03": ((-15.0, -15.0, 0.0), (15.0, 15.0, 220.0)),
    "Branch_Norway_Spruce_Hanging_Dead_01": ((-20.0, -20.0, -180.0), (20.0, 20.0, 0.0)),
    "Twig_Norway_Spruce_Dead_01": ((-6.0, -6.0, 0.0), (6.0, 6.0, 60.0)),
    "Twig_Norway_Spruce_Dead_02": ((-6.0, -6.0, 0.0), (6.0, 6.0, 45.0)),
    "Twig_Norway_Spruce_Dead_03": ((-6.0, -6.0, 0.0), (6.0, 6.0, 40.0)),
}
FAKE_DEBRIS = {"dead": ["Branch_Norway_Spruce_Dead_01", "Branch_Norway_Spruce_Dead_02", "Branch_Norway_Spruce_Dead_03",
                        "Branch_Norway_Spruce_Hanging_Dead_01"],
               "twig": ["Twig_Norway_Spruce_Dead_01", "Twig_Norway_Spruce_Dead_02", "Twig_Norway_Spruce_Dead_03"]}


def bounds_of(name):
    if name in ext.KIT:
        return (ext.KIT[name][1], ext.KIT[name][2])
    if name in FAKE_BOUNDS:
        return FAKE_BOUNDS[name]
    raise KeyError(name)


def run_plan():
    site = ext.Site(os.path.join(ROOT, "Assets", "Exterior", "forest_site.json"),
                    os.path.join(ROOT, "Assets", "Exterior", "SM_AH_ForestTerrain_heights.bin"))
    rocks = [("SM_Forest_Scatter_Rock_Set_01_%s" % c, (4.0, 11.0)) for c in "ABCDE"]
    plan = ext.plan_all(site, bounds_of, FAKE_TREES, rocks, FAKE_DEBRIS, [])
    return site, plan


def checks(site, plan):
    fails, notes = [], []
    rh = site.d["road_half"]
    for t in plan.trees:
        x, y, _ = t["loc"]
        r = t["trunk"]
        if site.d_path(x, y) < ext.WALK_CLEAR + r:
            fails.append("tree trunk in the path corridor at (%.0f, %.0f)" % (x, y))
        if site.d_road(x, y) < rh + ext.WALK_CLEAR + r:
            fails.append("tree trunk in the road corridor at (%.0f, %.0f)" % (x, y))
        if ext.dist_rect(x, y, site.building) < ext.BUILDING_CLEAR:
            fails.append("tree within 4 m of the building at (%.0f, %.0f)" % (x, y))
    for g, grp in plan.ism.items():
        if not grp["collide"]:
            continue
        for m, items in grp["meshes"].items():
            for (loc, rot, sc) in items:
                x, y = loc[0], loc[1]
                if g == "Rocks" and (site.d_path(x, y) < ext.WALK_CLEAR or site.d_road(x, y) < rh):
                    fails.append("rock with collision in a corridor at (%.0f, %.0f)" % (x, y))
    # fence must not cross the walk lines
    for m, items in plan.ism.get("Fence", {"meshes": {}})["meshes"].items():
        for (loc, rot, sc) in items:
            if site.d_path(loc[0], loc[1]) < ext.WALK_CLEAR + 40 or site.d_road(loc[0], loc[1]) < rh + 40:
                fails.append("fence piece %s on a walk line at (%.0f, %.0f)" % (m, loc[0], loc[1]))
    z0 = site.z(site.player_start[0], site.player_start[1])
    if abs(z0) > 5.0:
        fails.append("ground under the PlayerStart is z %.1f" % z0)
    n_inst = sum(len(v) for g in plan.ism.values() for v in g["meshes"].values())
    actors = plan.count()
    notes.append("actors %d (pieces %d, decals %d, lights %d, mist %d, ISM hosts %d), instances %d, trees %d (near %d, far %d)"
                 % (actors, len(plan.pieces), len(plan.decals), len(plan.lights), len(plan.fogs), len(plan.ism), n_inst,
                    len(plan.trees), sum(1 for t in plan.trees if t["band"] == "near"),
                    sum(1 for t in plan.trees if t["band"] == "far")))
    if actors > 4000:
        fails.append("too many actors: %d" % actors)
    kinds = {}
    for p in plan.pieces:
        kinds[p["kind"]] = kinds.get(p["kind"], 0) + 1
    notes.append("pieces: " + ", ".join("%d %s" % (v, k) for k, v in sorted(kinds.items())))
    notes.append("openings: " + ", ".join("%s %.0f wide, %.0f high" % (o["label"], o["half"] * 2, o["top"]) for o in plan.openings))
    notes.append("puddles %d, ground under PlayerStart z %.1f" % (len(site.puddles), z0))
    return fails, notes


# ============================================================================ drawing
def base_image(site, xs, ys, H, RGBA, x0, x1, y0, y1, px):
    """Hill-shaded terrain resampled to a regular image (north up)."""
    from scipy.interpolate import RegularGridInterpolator
    W, Hh = int((x1 - x0) / px), int((y1 - y0) / px)
    gx = np.linspace(x0, x1, W)
    gy = np.linspace(y1, y0, Hh)
    GY, GX = np.meshgrid(gy, gx, indexing="ij")
    q = np.stack([GY.ravel(), GX.ravel()], -1)
    Z = RegularGridInterpolator((ys, xs), H)(q).reshape(Hh, W)
    C = np.stack([RegularGridInterpolator((ys, xs), RGBA[..., c].astype(np.float32))(q).reshape(Hh, W)
                  for c in range(4)], -1) / 255.0
    dzx = np.gradient(Z, axis=1) / px
    dzy = -np.gradient(Z, axis=0) / px
    shade = np.clip(0.75 + (-dzx * 0.6 + dzy * 0.6) * 2.5, 0.35, 1.25)
    hnorm = np.clip(Z / 3000.0, 0, 1)[..., None]
    soil = np.array([96, 82, 58], np.float32) * (1 - hnorm) + np.array([150, 150, 140], np.float32) * hnorm
    col = soil.copy() * np.ones_like(C[..., :3])
    col = col * (1 - C[..., 2:3] * 0.6) + np.array([70, 105, 50], np.float32) * C[..., 2:3] * 0.6
    col = col * (1 - C[..., 0:1] * 0.7) + np.array([55, 40, 28], np.float32) * C[..., 0:1] * 0.7
    col = col * (1 - C[..., 1:2] * 0.85) + np.array([165, 160, 150], np.float32) * C[..., 1:2] * 0.85
    img = np.clip(col * shade[..., None], 0, 255).astype(np.uint8)
    return Image.fromarray(img, "RGB")


class View(object):
    def __init__(self, x0, x1, y0, y1, px, ox=0, oy=0):
        self.x0, self.x1, self.y0, self.y1, self.px, self.ox, self.oy = x0, x1, y0, y1, px, ox, oy

    def p(self, x, y):
        return (self.ox + (x - self.x0) / self.px, self.oy + (self.y1 - y) / self.px)

    def box(self, lo, hi):
        a, b = self.p(lo[0], hi[1]), self.p(hi[0], lo[1])
        return [a[0], a[1], b[0], b[1]]

    def inside(self, x, y, m=0):
        return self.x0 - m <= x <= self.x1 + m and self.y0 - m <= y <= self.y1 + m


def draw_common(d, v, site, plan, detail):
    # building zones
    for z in ext.ZONES:
        d.rectangle(v.box((z[1], z[3]), (z[2], z[4])), fill=(205, 205, 200) if z[5] == 1 else (185, 185, 182))
    # walk corridors
    for poly, half in ((site.path, ext.WALK_CLEAR), (site.road, site.d["road_half"] + ext.WALK_CLEAR), (site.spur, site.d["road_half"])):
        pts = [v.p(x, y) for x, y in poly]
        if detail:
            d.line(pts, fill=(235, 220, 170), width=max(1, int(2 * half / v.px)))
    d.line([v.p(x, y) for x, y in site.road], fill=(250, 250, 250), width=1)
    d.line([v.p(x, y) for x, y in site.spur], fill=(250, 250, 250), width=1)
    d.line([v.p(x, y) for x, y in site.path], fill=(240, 140, 30), width=2 if detail else 1)


def draw_pieces(d, v, plan):
    col = {"wall": (30, 30, 30), "window": (0, 190, 220), "header": (220, 40, 40), "jamb": (220, 40, 40),
           "soffit": (220, 40, 40), "parapet": (90, 90, 90), "coping": (90, 90, 90), "roof": None,
           "Pillar": (0, 0, 0), "Pilaster": (0, 0, 0), "Corner": (0, 0, 0), "bulkhead": (255, 220, 0)}
    for p in plan.pieces:
        if p["kind"] == "roof":
            continue
        lo, hi = ext.world_box(plan.bounds_of(p["mesh"]), p["loc"], p["rot"], p["scale"])
        if not v.inside(lo[0], lo[1], 2000):
            continue
        c = col.get(p["kind"], (120, 70, 30))
        if p["kind"] in ("parapet", "coping"):
            continue
        b = v.box(lo, hi)
        b = [min(b[0], b[2]), min(b[1], b[3]), max(b[0], b[2]) + 0.5, max(b[1], b[3]) + 0.5]
        if p["kind"] in ("CanopyRoof", "Hood", "pad", "CargoTarp", "cargo"):
            d.rectangle(b, outline=(150, 90, 40) if p["kind"] != "pad" else (120, 120, 120), width=2)
        else:
            d.rectangle(b, fill=c)


def draw_scatter(d, v, plan, detail):
    for g, grp in plan.ism.items():
        for m, items in grp["meshes"].items():
            for (loc, rot, sc) in items:
                if not v.inside(loc[0], loc[1]):
                    continue
                x, y = v.p(loc[0], loc[1])
                if g == "Rocks":
                    r = max(1.0, 9.0 * sc[0] / v.px)
                    d.ellipse([x - r, y - r, x + r, y + r], fill=(120, 120, 118), outline=(60, 60, 60))
                elif g == "Puddles":
                    r = max(1.5, 50.0 * sc[0] / v.px)
                    d.ellipse([x - r, y - r, x + r, y + r], fill=(70, 110, 170))
                elif g == "Fence":
                    d.point((x, y), fill=(0, 0, 0)) if not detail else d.rectangle([x - 1, y - 1, x + 1, y + 1], fill=(10, 10, 10))
                elif detail and g in ("Twigs", "DeadBranches", "Pebbles", "Rubble", "Gravel", "Downpipes", "RoofClutter"):
                    c = {"Twigs": (90, 60, 30), "DeadBranches": (120, 80, 40), "Pebbles": (140, 140, 140),
                         "Rubble": (150, 140, 130), "Gravel": (175, 170, 160), "Downpipes": (40, 40, 40),
                         "RoofClutter": (120, 120, 120)}[g]
                    d.point((x, y), fill=c)


def draw_trees(d, v, plan, trees, detail):
    for t in sorted(plan.trees, key=lambda t: t["band"]):
        x, y, _ = t["loc"]
        if not v.inside(x, y, 500):
            continue
        cx, cy = v.p(x, y)
        r = trees[t["variant"]]["radius"] * t["scale"] / v.px
        fill = (30, 70, 35) if t["band"] == "near" else (85, 100, 45)
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=fill, fill=None if detail else fill, width=1)
        tr = max(1.0, t["trunk"] / v.px)
        d.ellipse([cx - tr, cy - tr, cx + tr, cy + tr], fill=(20, 40, 20))


def draw_extras(d, v, site, plan, detail):
    if detail:
        for dc in plan.decals:
            x, y = dc["loc"][0], dc["loc"][1]
            if not v.inside(x, y):
                continue
            cx, cy = v.p(x, y)
            r = dc["size"][1] * 0.5 / v.px
            d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(140, 110, 80))
        for L in plan.lights:
            cx, cy = v.p(L["loc"][0], L["loc"][1])
            d.ellipse([cx - 4, cy - 4, cx + 4, cy + 4], fill=(255, 230, 0), outline=(0, 0, 0))
    for f in plan.fogs:
        cx, cy = v.p(f["loc"][0], f["loc"][1])
        r = f["scale"][0] * 100.0 / v.px
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(170, 200, 230))
    for nv in plan.navs:
        c, e = nv["centre"], nv["extent"]
        d.rectangle(v.box((c[0] - e[0], c[1] - e[1]), (c[0] + e[0], c[1] + e[1])), outline=(60, 160, 60))
    sx, sy = v.p(site.player_start[0], site.player_start[1])
    d.ellipse([sx - 5, sy - 5, sx + 5, sy + 5], fill=(230, 20, 20), outline=(0, 0, 0))
    d.line([sx, sy, sx + 14, sy], fill=(230, 20, 20), width=2)


def render(site, plan, out):
    xs, ys, H, RGBA, _ = gen.build_field()
    trees = FAKE_TREES
    # overview: whole terrain at 25 cm/px? -> 30000 cm / 1200 px
    X0, X1, Y0, Y1 = site.xs[0], site.xs[-1], site.ys[0], site.ys[-1]
    pxo = 25.0
    ov = base_image(site, xs, ys, H, RGBA, X0, X1, Y0, Y1, pxo)
    d = ImageDraw.Draw(ov)
    v = View(X0, X1, Y0, Y1, pxo)
    draw_common(d, v, site, plan, False)
    draw_trees(d, v, plan, trees, False)
    draw_scatter(d, v, plan, False)
    draw_pieces(d, v, plan)
    draw_extras(d, v, site, plan, False)
    # detail: x -3000..18500, y -4500..5000 at 12.5 cm/px -> two strips (west half / east half)
    strips = []
    for (a, b) in ((-3000.0, 7800.0), (7600.0, 18400.0)):
        y0d, y1d = -4200.0, 5000.0
        pxd = 6.25
        im = base_image(site, xs, ys, H, RGBA, a, b, y0d, y1d, pxd)
        dd = ImageDraw.Draw(im)
        vd = View(a, b, y0d, y1d, pxd)
        draw_common(dd, vd, site, plan, True)
        draw_extras(dd, vd, site, plan, True)
        draw_scatter(dd, vd, plan, True)
        draw_trees(dd, vd, plan, trees, True)
        draw_pieces(dd, vd, plan)
        strips.append(im)
    # close-ups: the entrance (1.5 cm/px) and the tunnel exit (2.5 cm/px)
    closes = []
    for (a, b, c0, c1, pxc) in ((-1000.0, 250.0, -1000.0, 1000.0, 1.5), (15000.0, 17200.0, -2100.0, 300.0, 2.5)):
        im = base_image(site, xs, ys, H, RGBA, a, b, c0, c1, pxc)
        dd = ImageDraw.Draw(im)
        vd = View(a, b, c0, c1, pxc)
        draw_common(dd, vd, site, plan, True)
        draw_extras(dd, vd, site, plan, True)
        draw_scatter(dd, vd, plan, True)
        draw_trees(dd, vd, plan, trees, True)
        draw_pieces(dd, vd, plan)
        closes.append(im)
    ch = max(c.height for c in closes)
    row = Image.new("RGB", (sum(c.width for c in closes) + 20, ch), (255, 255, 255))
    xx = 0
    for c in closes:
        row.paste(c, (xx, 0))
        xx += c.width + 20
    strips.append(row)
    W = max(ov.width, max(s.width for s in strips))
    canvas = Image.new("RGB", (W, ov.height + sum(s.height for s in strips) + 90), (255, 255, 255))
    canvas.paste(ov, (0, 30))
    yy = ov.height + 60
    for s in strips:
        canvas.paste(s, (0, yy))
        yy += s.height
    dc = ImageDraw.Draw(canvas)
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 18)
    except Exception:
        font = ImageFont.load_default()
    dc.text((8, 6), "AH_A07_Photoreal exterior - 300 x 300 m terrain (north up, 25 cm/px). Dark green = animated near-band "
            "trees, olive = far band, red dot = PlayerStart", fill=(0, 0, 0), font=font)
    dc.text((8, ov.height + 36), "Play space at 6.25 cm/px (west: forest approach + admin, east: A-07 + exit clearing). "
            "Pale band = 2.5 m walk corridor, black = facade, cyan = boarded windows, red = openings, yellow = lights, blue = puddles",
            fill=(0, 0, 0), font=font)
    canvas.save(out)
    return canvas.size


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "Docs", "Preview", "photoreal_exterior_plan.png"))
    args = ap.parse_args()
    site, plan = run_plan()
    fails, notes = checks(site, plan)
    for n in notes:
        print(n)
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    size = render(site, plan, args.out)
    print("wrote %s (%d x %d)" % (os.path.relpath(args.out, ROOT), size[0], size[1]))
    for f in fails[:40]:
        print("FAIL:", f)
    if fails:
        print("%d check(s) failed" % len(fails))
        sys.exit(1)
    print("all checks passed")


if __name__ == "__main__":
    main()
