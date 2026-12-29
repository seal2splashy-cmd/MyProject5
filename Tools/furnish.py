"""furnish.py - what makes a room look as if somebody used it: the furniture that isn't part of the plot. Metres, x east, y north, yaw anticlockwise, the same names as each floor's layout.
Every layout's props() ends with it, so the dressing, the lights and the nav mesh all know it's there.   python Tools/furnish.py [out_dir]   looks for things standing in each other, in doorways, or shutting a room off"""
import importlib
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def quarters(a, w, r):
    chair = lambda x, y, yaw: a("h:chair_down" if r.random() < .10 else "h:chair", x, y, 0, yaw + r.uniform(-16, 16))
    # the staff room: a kitchen along one side, coats, and somewhere to sit that isn't in front of the television
    w("Counter", "common", "s", 65.0); w("Counter", "common", "s", 67.03); w("PantryShelves", "common", "s", 69.2); a("Bin", 63.4, 8.5); a("LaundryTrolley", 70.9, 9.2, 0, 84)
    [w("Armchair", "common", "n", x, 0, .45, r.uniform(-12, 12)) for x in (55.4, 56.7, 58.0)]; a("h:low_table", 56.7, 18.0, 0, 4); a("Bedside", 54.35, 18.9, 0, -90, "Dead"); w("HookBench", "common", "e", 17.0); w("Notice_1", "common", "e", 15.2, 1.6); w("Notice_3", "common", "s", 58.2, 1.6)
    a("WorkTable", 68.6, 16.6, 0, 88); [chair(x, y, q) for x, y, q in ((67.6, 16.1, -90), (67.7, 17.2, -84), (69.6, 16.6, 92))]; a("Boxes", 55.0, 8.7, 0, 12); a("FilingCabinet", 62.6, 19.94, 0, 180); a("FilingCabinet", 63.1, 19.94, 0, 180); a("PlasticPalm", 70.6, 18.7, 0, 40)
    # the comfort office: more desks than there were people, and an aisle of everybody's files
    [(a("FilingCabinet", 80.7 + .49 * k, 24.02, 0, 180), a("FilingCabinet", 80.7 + .49 * k, 24.06, 0, 0)) for k in range(5)]; a("Desk", 77.2, 31.6, 0, 90); chair(76.2, 31.5, -90); a("Desk", 80.8, 31.7, 0, -90); chair(81.8, 31.7, 90); a("Bin", 78.6, 30.2); a("Boxes", 75.1, 29.2, 0, 84); a("Boxes", 75.0, 30.9, 0, 97)
    a("h:chair_down", 78.8, 25.6, 0, 200); w("Notice_7", "office", "n", 79.2, 1.6); w("Notice_1", "office", "w", 29.4, 1.6)
    # the tannoy room: they've all been taken down, and they've all been stood to face it
    for i in range(5):
        for j in range(7):
            if (i * 7 + j * 3) % 11 < 8 and abs(j - 3) > .5: a("h:speaker", 89.0 + .86 * i + r.uniform(-.09, .09), 26.0 + .68 * j + r.uniform(-.07, .07), .32, -90 + r.uniform(-9, 9))
    a("Desk", 85.0, 30.4, 0, 90); chair(86.0, 30.5, 94); a("Boxes", 85.2, 23.6, 0, 30) if False else None; a("LaundryTrolley", 94.6, 23.2, 0, 30); a("Boxes", 94.9, 32.6, 0, 12)
    # departures: nobody's lift has come yet
    for x in (86.0, 87.9, 89.8):
        a("h:chairs", x, 36.9, 0, -90 + r.uniform(-2, 2)); a("h:chairs", x, 43.0, 0, -90 + r.uniform(-2, 2)); x < 89 and a("h:chairs", x, 44.75, 0, -90 + r.uniform(-3, 3))
    a("Desk", 93.6, 42.6, 0, 0); chair(93.6, 43.6, 180); a("Bin", 83.0, 45.4); a("Boxes", 84.6, 45.5, 0, 4); a("Boxes", 88.9, 41.2, 0, 70); a("Boxes", 91.9, 36.9, 0, -20); a("LaundryTrolley", 83.0, 35.1, 0, 14); w("Notice_7", "departure", "w", 43.4, 1.6); w("Notice_3", "departure", "n", 85.4, 1.6)
    # the dance hall: a bar, and tables round the edge
    for y in (54.0, 56.03, 58.06): a("Counter", 65.95, y, 0, -90)
    [w("PantryShelves", "dance", "w", y) for y in (53.8, 55.8, 57.8)]; a("Boxes", 64.6, 51.6, 0, 80); a("PlasticPalm", 82.6, 62.6, 0, 60)
    for x, y in ((75.2, 48.2), (78.6, 48.4), (81.2, 50.6), (68.0, 50.9), (69.0, 60.6)):
        a("h:low_table", x, y, 0, r.uniform(0, 90)); chair(x - .75, y - .1, -90); chair(x + .75, y + .15, 90)
    # the dressing room, and the changing rooms
    a("Armchair", 73.6, 66.3, 0, 70); a("LaundryTrolley", 72.9, 68.6, 0, 96); a("Boxes", 64.6, 70.6, 0, 90); a("Bin", 74.8, 65.0); chair(66.6, 66.2, 30); w("Notice_1", "dressing", "w", 70.2, 1.6)
    for x in (21.0, 28.4): a("HookBench", x, 30.02, 0, 0); a("HookBench", x, 29.98, 0, 180)
    a("LaundryTrolley", 19.2, 32.9, 0, 6); a("Bin", 24.8, 33.5)
    # the kitchen
    [w("PantryShelves", "kitchen", "n", x) for x in (46.2, 48.2)]; w("PantryShelves", "kitchen", "s", 49.5); a("WorkTable", 40.6, 67.4, 0, -3); a("LaundryTrolley", 50.6, 72.9, 0, 100); a("Bin", 45.0, 73.5); a("Bin", 38.4, 64.5); a("Boxes", 37.2, 67.4, 0, 92)
    # laundry, plant, pictures
    a("Boxes", 50.4, 31.9, 0, 20); a("LaundryTrolley", 45.0, 31.9, 0, 82); w("HookBench", "laundry", "n", 40.4); a("Boxes", 36.8, 13.6, 0, 80); a("Boxes", 42.8, 17.6, 0, 92) if False else None; a("Bin", 56.0, 21.0); a("Boxes", 70.8, 33.2, 0, 4)


def farm(a, w, r):
    chair = lambda x, y, yaw: a("h:chair_down" if r.random() < .12 else "h:chair", x, y, 0, yaw + r.uniform(-16, 16))
    def pile(x, y, yaw, n=2): [a("Crate" if k < n - 1 or r.random() < .6 else "Crate_Hands", x + r.uniform(-.04, .04), y + r.uniform(-.04, .04), .64 * k, yaw + r.uniform(-9, 9)) for k in range(n)]
    # goods in: what came down with you
    a("Pallet", 3.6, 39.8, 0, 6); a("Pallet", 3.6, 39.8, .30, 2); pile(6.2, 34.9, 12, 2); a("q:LaundryTrolley", 8.5, 39.2, 0, 10); a("Trough", 1.7, 39.3, 0, 84)
    # the rest room: a kitchen, and another table for when there were more of them
    w("q:Counter", "rest", "w", 11.0); w("q:Lockers", "rest", "n", 20.4); w("q:Lockers", "rest", "n", 21.65); a("q:WorkTable", 23.6, 6.6, 0, 5); chair(23.0, 5.7, 0); chair(24.3, 5.8, 8); chair(23.7, 7.6, 180); a("q:LaundryTrolley", 20.4, 6.2, 0, 96)
    # the manager's: he liked having people in
    a("q:Desk", 42.4, 11.6, 0, 180); chair(42.4, 12.6, 184); chair(41.9, 10.5, 0); w("q:PantryShelves", "office", "n", 41.7); w("q:PantryShelves", "office", "n", 43.7); a("q:Desk", 33.6, 7.9, 0, 14); chair(33.7, 6.9, 10); a("q:Armchair", 31.6, 7.4, 0, -70)
    # goods out: it went up in crates
    a("Pallet", 84.4, 37.6, 0, 22); a("Pallet", 84.4, 37.6, .30, 16); pile(86.3, 36.2, 30, 3); pile(85.2, 35.3, 8, 1); a("h:chair", 88.7, 37.2, 0, 130)


def archive(a, w, r):
    chair = lambda x, y, yaw: a("h:chair_down" if r.random() < .12 else "h:chair", x, y, 0, yaw + r.uniform(-16, 16))
    # accessions
    a("Case_Small", 4.5, 33.6, 0, 20); a("CardsFloor", 6.2, 35.4, .003, 40)
    # vault 5 is where you woke, so it has what was in there: the rest of the ward, along the walls
    [a(k, x, y, 0, q) for k, x, y, q in (("h:bed_bare", 25.2, 22.7, 90), ("h:cabinet", 25.3, 21.2, -90), ("h:bed", 25.2, 19.6, 88), ("h:iv", 26.5, 21.5, 0), ("h:bed_bloody", 37.2, 15.4, 4), ("h:trolley", 28.0, 21.6, 70), ("h:cabinet", 30.4, 14.5, 0), ("h:trolley_empty", 37.6, 19.4, 96), ("h:curtain", 27.4, 19.0, 90), ("h:curtain_torn", 36.6, 23.0, 90), ("h:wheelchair", 36.6, 21.0, 40))]
    # the guards: another table, and nobody's cleared it
    a("q:WorkTable", 47.8, 17.0, 0, 8); chair(47.0, 16.1, 0); chair(48.6, 16.2, 12); chair(47.9, 18.0, 186); a("q:LaundryTrolley", 43.6, 17.8, 0, 12); a("Case_Small", 51.0, 19.2, 0, 10); a("Case_Small", 51.0, 19.2, .75, 34); w("q:PantryShelves", "guards", "n", 50.4)
    # the weighing room: everybody's boots, and what they weighed in at
    [w("q:Lockers", "weighing", "n", 85.2 + 1.25 * k) for k in range(3)]; w("q:HookBench", "weighing", "s", 88.7); a("q:Desk", 95.6, 24.8, 0, -90); chair(96.6, 24.9, 90); a("CardsFloor", 92.0, 16.0, .003, 90)
    # dispatch
    a("Case_Big", 90.3, 38.9, 0, 14); a("Case_Small", 88.8, 38.7, 0, -8); a("f:Pallet", 88.9, 34.2, 0, 18); a("Case_Small", 88.9, 34.2, .30, 30); a("h:trolley_empty", 92.6, 38.0, 0, 86)


def lockdown(a, w, r):
    chair = lambda x, y, yaw: a("h:chair_down" if r.random() < .12 else "h:chair", x, y, 0, yaw + r.uniform(-16, 16))
    # the porch: somebody's front hall, and it's laid for company
    a("q:CanteenTable_Laid", 91.4, 50.3, 0, 92); a("q:Candles", 91.4, 50.84, .75, 92); [chair(x, y, q) for x, y, q in ((90.1, 49.7, -90), (90.1, 51.0, -84), (92.7, 49.6, 90), (92.7, 50.9, 96))]
    w("q:Wardrobe_Ajar", "porch", "w", 51.3); w("CoatHooks", "porch", "s", 90.7); a("h:chair", 92.4, 54.5, 0, 24); w("Frame_A", "porch", "e", 47.6)


def more(floor):
    """[(mesh, x, y, z, yaw, tag)]"""
    Y = importlib.import_module(floor + "_layout"); o = []
    def a(n, x, y, z=0., yaw=0., tag=None): o.append((n, x, y, z, yaw, tag)); return True
    def w(n, room, side, at, z=0., off=0., turn=0., tag=None): x, y, q = Y.wall(room, side, at, off); return a(n, x, y, z, q + turn, tag)
    globals()[floor](a, w, random.Random("furnish " + floor))
    return o


# ------------------------------------------------------------------------------------------------ does it fit
def _sizes():
    import ast
    import json
    S = json.load(open(os.path.join(HERE, "furnish_sizes.json")))
    for n in ast.walk(ast.parse(open(os.path.join(HERE, "build_hospital_ue59.py"), encoding="utf-8").read())):
        if isinstance(n, ast.Assign) and getattr(n.targets[0], "id", "") == "MESH":
            return S, {k.arg: k.value.value for k in n.value.keywords if isinstance(k.value, ast.Constant)}
    return S, {}


THROUGH = ("Room", "Sign", "Notice", "Sky", "Mural", "Numbers", "Pendant", "Sconce", "MirrorBall", "HookRail", "Candles", "Cards", "Lane", "Wood", "Bracken", "Cloth", "Moon", "h:ceil", "h:lift", "h:speaker", "h:lamp", "h:strap", "Strips", "Fan", "Rail", "Lamp", "x:", "Tree", "FarmWalls", "BigLamp", "Bulkhead", "Batten", "Skylight", "Truss", "RoadPaint", "Lawn",
           "Grass", "CableTray", "Beacon", "DoorCard", "h:light", "h:silver", "Street", "VaultFrame", "CargoShaft", "RoofLight", "HornWall", "Rails", "DoorMat", "h:tiles", "StripLamp", "SkyDoor", "BigFrame", "BigLeaf", "Skin", "Fence", "Rack", "SunRail", "Sheeting", "Digit", "YourNumber", "VentGrille", "PorchLamp")


def _box(floor, S, M, q):
    n, x, y, z, yaw = q[:5]; k = n if n[:2] in ("q:", "f:", "a:", "l:") else "h:" + M.get(n[2:], "?") if n.startswith("h:") else dict(quarters="q:", farm="f:", archive="a:", lockdown="l:")[floor] + n
    if k not in S: return None
    a, b, c, d, e, f = S[k]; s = q[6] if len(q) > 6 and isinstance(q[6], (int, float)) else 1.; t = math.radians(yaw); u = (math.cos(t), math.sin(t)); v = (-u[1], u[0])
    return [(x + s * (i * u[0] + j * v[0]), y + s * (i * u[1] + j * v[1])) for i, j in ((a, b), (d, b), (d, e), (a, e))], z + c * s, z + f * s


def _meet(A, B):
    """how far two boxes on the floor are into each other (m)"""
    best = 1e9
    for P in (A, B):
        for i in range(2):
            ex, ey = P[i + 1][0] - P[i][0], P[i + 1][1] - P[i][1]; L = math.hypot(ex, ey) or 1.; n = (-ey / L, ex / L)
            a, b = [p[0] * n[0] + p[1] * n[1] for p in A], [p[0] * n[0] + p[1] * n[1] for p in B]; best = min(best, min(max(a), max(b)) - max(min(a), min(b)))
    return best


def _on(x, y, P):
    """is it standing on this one"""
    s = [(P[(i + 1) % 4][0] - P[i][0]) * (y - P[i][1]) - (P[(i + 1) % 4][1] - P[i][1]) * (x - P[i][0]) for i in range(4)]
    return min(s) >= 0 or max(s) <= 0


def check(floor, out=None):
    from PIL import Image, ImageDraw
    S, M = _sizes(); Y = importlib.import_module(floor + "_layout"); P = Y.P; new = more(floor); bad = 0
    keep = Y.props(); mine = set(tuple(q[:5]) for q in new); old = [q for q in keep if tuple(q[:5]) not in mine]; put = [q for q in keep if tuple(q[:5]) in mine]
    if len(put) != len(new): print("  %s: %d of %d moved out of somebody's way: %s" % (floor, len(new) - len(put), len(new), [q[0] for q in new if tuple(q[:5]) not in set(tuple(p[:5]) for p in keep)]))
    B = [(q, _box(floor, S, M, q)) for q in old if not q[0].startswith(THROUGH)]; N = [(q, _box(floor, S, M, q)) for q in put]
    for q, b in N:
        if not b: print("  ? no size for", q[0]); bad += 1
    N = [(q, b) for q, b in N if b]; B = [(q, b) for q, b in B if b]
    for i, (q, b) in enumerate(N):
        if q[0].startswith(THROUGH) and q[0] != "h:speaker": continue
        for p, c in B + N[:i]:
            d = _meet(b[0], c[0])
            if d > .06 and min(b[2], c[2]) - max(b[1], c[1]) > .05 and not (q[3] > .1 and _on(q[1], q[2], c[0])): print("  %s at %.1f %.1f is %.0f cm into %s at %.1f %.1f" % (q[0], q[1], q[2], d * 100, p[0], p[1], p[2])); bad += 1
    # every way in still leads to every other way in
    import collections
    import numpy as np
    R = P.ROOMS; X0 = min(v[0] for v in R.values()) - 1; Y0 = min(v[1] for v in R.values()) - 1; X1 = max(v[0] + v[2] for v in R.values()) + 1; Y1 = max(v[1] + v[3] for v in R.values()) + 1; K = 10
    W, H = int((X1 - X0) * K), int((Y1 - Y0) * K); im = Image.new("L", (W, H), 0); D = ImageDraw.Draw(im); at = lambda x, y: ((x - X0) * K, (Y1 - y) * K)
    for q, b in B + N:
        if b[1] < 1.2 and b[2] > .35 and not (q[0].startswith("h:speaker") and q[3] > 1): D.polygon([at(*p) for p in b[0]], fill=255)
    solid = np.array(im) > 0; r = 4; pad = np.zeros_like(solid)
    for i in range(-r, r + 1):
        for j in range(-r, r + 1):
            if i * i + j * j <= r * r + 1: pad |= np.roll(np.roll(solid, i, 0), j, 1)
    for room in sorted(set(k for q in put for k, v in R.items() if v[0] <= q[1] <= v[0] + v[2] and v[1] <= q[2] <= v[1] + v[3])):
        x, y, w, d = R[room][:4]; doors = []
        for dd in P.DOORS:
            if room in dd[:2] and dd[2] > .6:
                ax, ay, bx, by = P.hole(dd); cx, cy = (ax + bx) / 2, (ay + by) / 2; cx += .55 * (abs(cx - x) < .01) - .55 * (abs(cx - x - w) < .01); cy += .55 * (abs(cy - y) < .01) - .55 * (abs(cy - y - d) < .01); doors.append((dd, cx, cy))
        if not doors: continue
        def cell(px, py): a = at(px, py); return int(a[1]), int(a[0])
        lo, hi = cell(x + .35, y + d - .35), cell(x + w - .35, y + .35); seen = set(); go = collections.deque([cell(*doors[0][1:])]); seen.add(go[0])
        while go:
            i, j = go.popleft()
            for a, b in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
                if lo[0] <= a <= hi[0] and lo[1] <= b <= hi[1] and (a, b) not in seen and not pad[a, b]: seen.add((a, b)); go.append((a, b))
        for dd, cx, cy in doors:
            if pad[cell(cx, cy)] or not any((i, j) in seen for i in range(cell(cx, cy)[0] - 2, cell(cx, cy)[0] + 3) for j in range(cell(cx, cy)[1] - 2, cell(cx, cy)[1] + 3)): print("  %s: can't get to the door to %s" % (room, dd[1] if dd[0] == room else dd[0])); bad += 1
    if out:
        k = 24; im = Image.new("RGB", (int((X1 - X0) * k), int((Y1 - Y0) * k)), (22, 22, 24)); D = ImageDraw.Draw(im); at = lambda x, y: ((x - X0) * k, (Y1 - y) * k)
        for x, y, w, d, *_ in R.values(): D.rectangle([*at(x, y + d), *at(x + w, y)], fill=(54, 54, 56), outline=(170, 170, 160))
        for q, b in B: D.polygon([at(*p) for p in b[0]], outline=(150, 150, 150))
        for q, b in N: D.polygon([at(*p) for p in b[0]], outline=(255, 190, 60)); D.text(at(q[1], q[2]), q[0].split(":")[-1][:9], fill=(255, 220, 140))
        for dd in P.DOORS: ax, ay, bx, by = P.hole(dd); D.line([at(ax, ay), at(bx, by)], fill=(90, 220, 120), width=5)
        im.save(os.path.join(out, "furnish_%s.png" % floor))
    print("%s: %d more things, %d wrong" % (floor, len(put), bad)); return bad


if __name__ == "__main__":
    sys.exit(sum(check(f, sys.argv[1] if len(sys.argv) > 1 else None) for f in ("quarters", "farm", "archive", "lockdown")) > 0)
