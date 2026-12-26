"""
quarters_plan.py - the second floor, "the quarters": every room in metres (x east, y north), what joins to what, and a drawing of it.
    python Tools/quarters_plan.py [out.jpg]
Checks that nothing overlaps, every door is on a wall both rooms share, and you can walk everywhere, by more than one way round.
The builder will read ROOMS and DOORS from here, as build_hospital_ue59.py reads hospital_layout.py. Multiples of 2 m: the kit's walls are.
"""
import collections
import os
import random
import sys

# name: x, y, w, d, ceiling height, label, note
ROOMS = collections.OrderedDict(
    arrival=(6, 36, 12, 8, 3.2, "Arrivals", "the lift you came in"),
    promenade=(18, 34, 64, 12, 7.0, "The promenade", "a fake high street under a painted sky. The sky goes out"),
    departure=(82, 34, 14, 12, 4.0, "Departures", "the lift up. It wants your card"),
    link=(18, 46, 2, 26, 2.6, "", ""),
    dorm_a=(2, 52, 16, 2, 2.6, "", ""), dorm_b=(20, 52, 12, 2, 2.6, "", ""), dorm_c=(2, 64, 16, 2, 2.6, "", ""), dorm_d=(20, 64, 12, 2, 2.6, "", ""),
    crawl_a=(2, 58, 16, 2, 1.2, "", ""), crawl_b=(20, 58, 12, 2, 1.2, "", ""),
    washrooms=(12, 72, 16, 8, 2.8, "Washrooms", "Red or Blue"),
    canteen=(36, 46, 24, 18, 4.6, "The canteen", "The Table"),
    kitchen=(36, 64, 16, 10, 3.2, "Kitchen", "ovens, hooks, gas"),
    pantry=(52, 64, 8, 10, 3.0, "Cold pantry", ""),
    back=(60, 66, 4, 4, 2.6, "", ""), goods=(32, 64, 4, 2, 2.6, "", ""),
    dance=(64, 46, 20, 18, 5.0, "The dance hall", "a wall of mirrors, and one on wheels"),
    dressing=(64, 64, 12, 8, 3.0, "Dressing room", ""),
    changing=(18, 26, 14, 8, 2.8, "Changing rooms", ""),
    pool=(4, 6, 28, 20, 5.5, "The baths", "The Drowned"),
    plant=(32, 6, 12, 14, 4.0, "Plant room", "the drain valve"),
    laundry=(36, 20, 16, 14, 4.0, "Laundry", "presses that still work"),
    cinema=(54, 20, 18, 14, 4.6, "Pictures & games", "one arcade machine is still on"),
    common=(54, 8, 18, 12, 3.2, "Staff room", ""),
    chapel=(72, 8, 14, 14, 5.0, "Chapel", "five survivors. There should be four"),
    office=(74, 22, 10, 12, 3.0, "Comfort office", "everybody's file"),
    tannoy=(84, 22, 12, 12, 3.0, "Tannoy room", "empty. The wires go up"),
)
for row, (y, side) in enumerate(((48, "dorm_a"), (54, "dorm_a"), (60, "dorm_c"), (66, "dorm_c"))):
    for k, x in enumerate((2, 6, 10, 14, 20, 24, 28)):
        ROOMS["bed_%d%d" % (row + 1, k + 1)] = (x, y, 4, 4, 2.6, "", "")

# which two rooms, and how wide the hole is (0.9 a door, 1.8 a pair, more = open). Where along the shared wall: 0..1
DOORS = [("arrival", "promenade", 6, .5), ("promenade", "departure", 1.8, .5), ("promenade", "link", 1.8, .5), ("promenade", "canteen", 4, .5), ("promenade", "dance", 1.8, .4), ("promenade", "changing", 1.8, .3), ("promenade", "laundry", 1.8, .6),
         ("promenade", "cinema", 1.8, .4), ("promenade", "office", .9, .3), ("link", "dorm_a", 1.8, .5), ("link", "dorm_b", 1.8, .5), ("link", "dorm_c", 1.8, .5), ("link", "dorm_d", 1.8, .5), ("link", "crawl_a", .9, .5), ("link", "crawl_b", .9, .5), ("link", "washrooms", 1.8, .5),
         ("dorm_d", "goods", .9, .5), ("goods", "kitchen", .9, .5), ("canteen", "kitchen", 1.8, .3), ("kitchen", "pantry", .9, .6), ("pantry", "back", .9, .5), ("back", "dressing", .9, .5), ("dance", "dressing", .9, .3), ("changing", "pool", 1.8, .6), ("pool", "plant", .9, .5),
         ("plant", "laundry", .9, .5), ("cinema", "common", .9, .7), ("common", "chapel", .9, .4), ("chapel", "office", .9, .5), ("office", "tannoy", .9, .4), ("tannoy", "departure", .9, .5)]
for row, hall in ((1, "dorm_a dorm_b"), (2, "dorm_a dorm_b"), (3, "dorm_c dorm_d"), (4, "dorm_c dorm_d")):
    a, b = hall.split()
    DOORS += [(a if k < 5 else b, "bed_%d%d" % (row, k), .9, .3 if k % 2 else .7) for k in range(1, 8)]
DOORS += [("crawl_a", "bed_22", .6, .5), ("crawl_a", "bed_34", .6, .5), ("crawl_b", "bed_26", .6, .5), ("crawl_b", "bed_35", .6, .5)]        # vents


def shared(a, b):
    """the wall two rooms share: (x0, y0, x1, y1) or None"""
    ax, ay, aw, ad = ROOMS[a][:4]; bx, by, bw, bd = ROOMS[b][:4]
    y0, y1, x0, x1 = max(ay, by), min(ay + ad, by + bd), max(ax, bx), min(ax + aw, bx + bw)
    if y1 > y0 and (ax + aw == bx or bx + bw == ax):
        x = bx if ax + aw == bx else ax; return x, y0, x, y1
    if x1 > x0 and (ay + ad == by or by + bd == ay):
        y = by if ay + ad == by else ay; return x0, y, x1, y


def hole(d):
    """a door's two ends"""
    a, b, w, t = d; x0, y0, x1, y1 = shared(a, b); L = (x1 - x0) + (y1 - y0); w = min(w, L); c = w / 2 + (L - w) * t; e = ((x1 > x0) * 1., (y1 > y0) * 1.)
    return x0 + e[0] * (c - w / 2), y0 + e[1] * (c - w / 2), x0 + e[0] * (c + w / 2), y0 + e[1] * (c + w / 2)


def check():
    N = list(ROOMS); bad = []
    for i, a in enumerate(N):
        ax, ay, aw, ad = ROOMS[a][:4]
        if any(v % 2 for v in (ax, ay, aw, ad)): bad.append("%s is off the 2 m grid" % a)
        for b in N[i + 1:]:
            bx, by, bw, bd = ROOMS[b][:4]
            if ax < bx + bw and bx < ax + aw and ay < by + bd and by < ay + ad: bad.append("%s overlaps %s" % (a, b))
    bad += ["%s and %s don't touch" % d[:2] for d in DOORS if not shared(*d[:2])]
    G = collections.defaultdict(set)
    for a, b, *_ in DOORS: G[a].add(b); G[b].add(a)
    def reach(cut=None):
        seen, todo = {"promenade"}, ["promenade"]
        while todo:
            a = todo.pop()
            for b in G[a]:
                if b not in seen and frozenset((a, b)) != cut: seen.add(b); todo.append(b)
        return seen
    bad += ["can't get to " + r for r in set(N) - reach()]
    big = [r for r in N if not r.startswith("bed") and r not in ("arrival", "washrooms", "link")]          # you come and go from the promenade
    one = sorted({r for d in DOORS for r in set(big) - reach(frozenset(d[:2]))})
    area = sum(r[2] * r[3] for r in ROOMS.values())
    return bad, one, area


def draw(out):
    from PIL import Image, ImageDraw, ImageFilter, ImageFont
    import numpy as np
    S = 24; W, H = 100 * S + 160, 97 * S + 250; R = random.Random(4); ox, oy = 90, H - 170
    n = np.zeros((H, W)); g = np.random.default_rng(3)
    for k, a in ((8, 9), (40, 13), (160, 20)): n += np.asarray(Image.fromarray(g.standard_normal((H // k + 2, W // k + 2)).astype(np.float32)).resize((W, H), Image.BICUBIC)) * a * .24
    yy, xx = np.mgrid[0:H, 0:W]; v = ((xx / W - .5) ** 2 + (yy / H - .5) ** 2) * 95; im = Image.fromarray(np.clip(np.stack([224 + n - v, 208 + n - v * 1.05, 166 + n - v * 1.15], -1), 0, 255).astype(np.uint8)); D = ImageDraw.Draw(im, "RGBA")
    F = lambda s, k="Regular": ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Assets", "Fonts", "CrimsonText-%s.ttf" % k), s)
    P = lambda x, y: (ox + x * S - 20, oy - y * S + 40)
    ink, red, pale = (33, 22, 14, 255), (134, 22, 16, 255), (246, 236, 205, 105)
    def line(x0, y0, x1, y1, c=ink, w=6):
        m = max(2, int((abs(x1 - x0) + abs(y1 - y0)) / 1.5)); Q = [P(x0 + (x1 - x0) * i / m, y0 + (y1 - y0) * i / m) for i in range(m + 1)]; D.line([(a + R.uniform(-1.6, 1.6), b + R.uniform(-1.6, 1.6)) for a, b in Q], fill=c, width=w, joint="curve")
    def text(x, y, s, size, c=ink, k="Regular"): D.text(P(x, y), s, font=F(size, k), fill=c, anchor="mm")
    tint = dict(pool=(70, 120, 125, 70), promenade=(214, 170, 90, 85), departure=(134, 22, 16, 45), arrival=(134, 22, 16, 45), crawl_a=(60, 50, 40, 90), crawl_b=(60, 50, 40, 90))
    for r, (x, y, w, d, *_) in ROOMS.items(): D.rectangle([P(x, y + d), P(x + w, y)], fill=tint.get(r, pale))
    x, y, w, d = 9, 10, 18, 12; D.rectangle([P(x, y + d), P(x + w, y)], fill=(20, 48, 54, 225)); [line(x, a, x + w, a, (190, 215, 205, 60), 2) for a in range(y + 2, y + d, 2)]
    for r, (x, y, w, d, *_) in ROOMS.items():
        for q in ((x, y, x + w, y), (x + w, y, x + w, y + d), (x + w, y + d, x, y + d), (x, y + d, x, y)): line(*q, w=4 if r.startswith(("bed", "crawl")) else 7)
    for d in DOORS:
        x0, y0, x1, y1 = hole(d); D.line([P(x0, y0), P(x1, y1)], fill=(226, 208, 160, 255), width=11)
        if d[2] == .6: D.line([P(x0, y0), P(x1, y1)], fill=red, width=5)
    box = lambda x, y, w, d, c=(90, 74, 52, 150): D.rectangle([P(x, y + d), P(x + w, y)], outline=c, width=2, fill=(250, 242, 214, 90))
    for r, (x, y, *_) in ROOMS.items():                                                      # what's in them
        if r.startswith("bed"): box(x + .4, y + .5, 1., 2.1); box(x + 2.6, y + .5, 1., 2.1)
    for i in range(5):
        for j in range(3):
            if (i, j) != (2, 1): box(38 + i * 4.3, 48.2 + j * 5.2, 3.2, 1.1)
    line(52.4, 54.2, 54.4, 58.6, red, 3); line(54.4, 58.6, 44., 63.2, red, 3)                           # dragged off
    for i in range(6): box(21 + i * 10, 44.4, 5.5, 1.3); box(23 + i * 10, 34.3, 4.5, 1.2)
    for i in range(9): D.ellipse([P(22 + i * 7 - .5, 38.2), P(22 + i * 7 + .5, 37.2)], outline=(90, 74, 52, 200), width=2)
    line(64.4, 63.6, 83.6, 63.6, (60, 130, 140, 230), 6); line(73, 50, 77, 51.2, (60, 130, 140, 230), 6)
    for i in range(5): box(38 + i * 2.8, 21, 1.8, 1.8)
    for i in range(4): box(74.6, 9.2 + i * 1.7, 3.6, .6); box(79.8, 9.2 + i * 1.7, 3.6, .6)
    for i in range(3): box(56, 22 + i * 2.6, 11, .9)
    for i in range(7): box(13 + i * 2, 77.6, 1.4, 1.9)
    for r, (x, y, w, d, h, label, note) in ROOMS.items():
        if not label: continue
        cx, cy = x + w / 2, y + d / 2; light = r == "pool"; big = 46 if w * d > 250 else 36 if w > 11 else 30
        if r == "canteen": cy = 47.2 + 8.2
        if r in ("cinema",): cy += 3.6
        if r == "laundry": cy += 2.5
        if r == "chapel": cy += 3.4
        if r == "promenade": cy += 1.3
        if r == "washrooms": cy -= 1.
        foe = note in ("The Table", "The Drowned", "Red or Blue")
        text(cx, cy + (.75 if note else 0), label, big, (238, 230, 205, 255) if light else ink)
        if note:
            words, L = note.split(), [""]
            for q in words:
                if F(25, "Italic").getlength((L[-1] + " " + q).strip()) > (w - .8) * S: L.append("")
                L[-1] = (L[-1] + " " + q).strip()
            for i, s in enumerate(L): text(cx, cy - .75 - i * 1.0, s, 31 if foe else 25, (240, 150, 130, 255) if light else red if foe else (70, 52, 34, 255), "Italic")
    D.text(P(2, 91.2), "The quarters", font=F(92), fill=ink, anchor="ls"); D.text(P(2, 88.6), "Three punches on your card and the lift will take you: bath, dinner, bed.", font=F(34, "Italic"), fill=ink, anchor="ls")
    D.text(P(2, 86.7), "Lights out every few minutes, for ninety seconds. Everybody who lives here gets up.", font=F(34, "Italic"), fill=red, anchor="ls")
    D.text(P(2, 71.2), "28 bedrooms", font=F(38), fill=ink, anchor="ls"); pass
    D.text(P(29, 74.6), "Hat Man, the Lodger", font=F(31, "Italic"), fill=red, anchor="ls"); line(30.8, 74.2, 30.2, 70.4, red, 3)
    D.text(P(2, 74.2), "Knockers in the walls", font=F(27, "Italic"), fill=ink, anchor="ls")
    line(2, 1.8, 12, 1.8, ink, 4); text(7, .8, "10 metres", 27, ink, "Italic")
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import hospital_layout as Y                 # the floor before, to the same scale
    for p, x, y, *_ in Y.floor_one():
        if p.startswith("floor"): D.rectangle([P(61 + x, 78.5 + y + 2), P(61 + x + 2, 78.5 + y)], fill=(134, 22, 16, 70))
    D.text(P(61, 75.4), "the whole hospital, to the same scale", font=F(30, "Italic"), fill=red, anchor="ls")
    im.save(out, quality=90); print(out, im.size)


if __name__ == "__main__":
    bad, one, area = check()
    print("rooms %d, doors %d, floor %d m2" % (len(ROOMS), len(DOORS), area)); print("wrong:", bad or "nothing"); print("only one way in:", one or "none")
    if len(sys.argv) > 1: draw(sys.argv[1])
    sys.exit(bool(bad))
