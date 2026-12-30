"""farm_plan.py - the third floor, "the farm": where they grew the parts. Rooms in metres (x east, y north), what joins to what.   python Tools/farm_plan.py [out.jpg]
Same rules as quarters_plan.py (and its geometry): multiples of 2 m, nothing overlaps, you can get everywhere and mostly by two ways."""
import collections
import inspect
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import quarters_plan as _Q

# name: x, y, w, d, ceiling height, label, note
ROOMS = collections.OrderedDict(
    arrival=(0, 32, 10, 10, 3.2, "Goods in", "the lift you came in"),
    wash=(10, 34, 8, 6, 3.0, "Wash down", ""),
    nave=(18, 32, 12, 10, 6.0, "Sorting", "belts, scales, crates"),
    control=(30, 32, 16, 10, 3.4, "Control", "a window on the tree"),
    hall_a=(18, 42, 28, 18, 6.0, "Hall A: hands", ""),
    hall_b=(18, 14, 28, 18, 6.0, "Hall B: hearts", ""),
    hall_c=(46, 48, 28, 16, 6.0, "Hall C: skin", "sheets of it, in rows"),
    hall_d=(46, 10, 28, 16, 6.0, "Hall D: ears", "they can hear you"),
    atrium=(46, 26, 28, 22, 9.0, "The Orchard", "one tree"),
    nitro=(0, 42, 18, 14, 4.5, "Nitrogen", "breaker A"),
    pump=(0, 16, 18, 16, 4.5, "Feed tanks", "blood, mostly"),
    compost=(0, 4, 18, 12, 4.0, "Compost", "breaker B"),
    rest=(18, 4, 12, 10, 3.2, "Rest room", ""),
    office=(30, 4, 16, 10, 3.2, "Manager", ""),
    butchery=(74, 48, 16, 12, 4.2, "Cutting room", "the line's still moving"),
    cold=(74, 60, 16, 8, 3.6, "Cold store", ""),
    smoke=(90, 48, 8, 12, 4.0, "Smokehouse", "gas"),
    furnace=(90, 60, 8, 8, 4.0, "Furnace", "breaker C"),
    hanging=(74, 42, 22, 6, 4.0, "Hanging", ""),
    gallery=(74, 32, 6, 10, 5.0, "", ""),
    depart=(80, 32, 16, 10, 4.0, "Goods out", "the lift up. It wants all four breakers"),
    loading=(74, 26, 22, 6, 3.4, "Loading", ""),
    pens=(74, 10, 16, 16, 4.5, "The pens", "the Flock"),
    seeds=(90, 10, 10, 16, 3.2, "Cuttings", "breaker D"),
    tunnel_n=(18, 60, 28, 2, 2.4, "", ""), tunnel_s=(46, 8, 28, 2, 2.4, "", ""),
)
# which two rooms, how wide the hole is (0.9 a door, 1.8 a pair, 1.9 no door and tall enough for what's on the hooks, more = open), where along the shared wall
DOORS = [("arrival", "wash", 1.8, .5), ("wash", "nave", 1.8, .5), ("nave", "hall_a", 4, .5), ("nave", "hall_b", 4, .5), ("nave", "control", .9, .3), ("control", "atrium", 1.8, .15),
         ("arrival", "nitro", .9, .5), ("arrival", "pump", .9, .5), ("hall_a", "nitro", 1.8, .6), ("hall_b", "pump", 1.8, .4), ("pump", "compost", .9, .3), ("compost", "hall_b", .9, .5), ("compost", "rest", .9, .4), ("rest", "hall_b", .9, .5),
         ("rest", "office", .9, .6), ("office", "hall_b", .9, .6), ("office", "tunnel_s", .9, .5), ("tunnel_s", "hall_d", .9, .8), ("hall_a", "tunnel_n", .9, .12), ("tunnel_n", "hall_c", .9, .5),
         ("hall_a", "atrium", 3, .5), ("hall_b", "atrium", 3, .5), ("hall_c", "atrium", 4, .5), ("hall_d", "atrium", 4, .5), ("atrium", "gallery", 3, .5), ("gallery", "depart", 1.8, .5), ("atrium", "hanging", 1.8, .5), ("atrium", "loading", 1.8, .5),
         ("hall_c", "butchery", 1.8, .4), ("hall_c", "cold", .9, .5), ("butchery", "cold", 1.9, .218), ("butchery", "cold", 1.9, .782), ("butchery", "hanging", 1.8, .3), ("butchery", "smoke", .9, .5), ("cold", "furnace", .9, .5), ("smoke", "furnace", .9, .5), ("smoke", "hanging", .9, .4),
         ("hanging", "depart", .9, .75), ("loading", "depart", .9, .75), ("loading", "pens", 1.8, .3), ("loading", "seeds", .9, .5), ("pens", "seeds", .9, .5), ("hall_d", "pens", 1.8, .5)]
for _f in (_Q.shared, _Q.hole): exec(inspect.getsource(_f), globals())


def door_height(d):
    a, b, w, t = d
    return 3.3 if w == 1.9 else 2.05 if w < 1 else 2.3 if w < 3 else min(ROOMS[a][4], ROOMS[b][4], 3.6) - .1


def check():
    N = list(ROOMS); bad = []
    for i, a in enumerate(N):
        ax, ay, aw, ad = ROOMS[a][:4]
        if any(v % 2 for v in (ax, ay, aw, ad)): bad.append(a + " is off the grid")
        for b in N[i + 1:]:
            bx, by, bw, bd = ROOMS[b][:4]
            if ax < bx + bw and bx < ax + aw and ay < by + bd and by < ay + ad: bad.append("%s overlaps %s" % (a, b))
    bad += ["%s and %s don't touch" % d[:2] for d in DOORS if not shared(*d[:2])]; bad += ["the hole %s-%s doesn't fit" % d[:2] for d in DOORS if shared(*d[:2]) and max(abs(shared(*d[:2])[2] - shared(*d[:2])[0]), abs(shared(*d[:2])[3] - shared(*d[:2])[1])) < d[2] + .1]
    def reach(cut=None):
        seen, todo = {"arrival"}, ["arrival"]
        while todo:
            a = todo.pop()
            for i, d in enumerate(DOORS):
                if i != cut and a in d[:2]:
                    b = d[1] if d[0] == a else d[0]
                    if b not in seen: seen.add(b); todo.append(b)
        return seen
    bad += ["can't get to " + r for r in set(N) - reach()]
    return bad, sorted({r for i in range(len(DOORS)) for r in set(N) - reach(i)}), sum(r[2] * r[3] for r in ROOMS.values())


def draw(out):
    from PIL import Image, ImageDraw, ImageFont
    S = 17; im = Image.new("RGB", (102 * S, 72 * S), (22, 18, 28)); D = ImageDraw.Draw(im); Y = lambda y: (70 - y) * S; X = lambda x: (x + 1) * S; f = ImageFont.truetype(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Assets", "Fonts", "CrimsonText-SemiBold.ttf"), 26); g = ImageFont.truetype(f.path, 18)
    for r, (x, y, w, d, h, l, n) in ROOMS.items():
        c = (92, 52, 140) if r.startswith("hall") else (140, 40, 48) if r == "atrium" else (70, 84, 92) if r in ("arrival", "depart") else (64, 58, 66); D.rectangle([X(x), Y(y + d), X(x + w), Y(y)], fill=c, outline=(226, 214, 196), width=3)
        D.text((X(x + w / 2), Y(y + d / 2) - 10), l, font=f, fill=(240, 230, 214), anchor="mm"); D.text((X(x + w / 2), Y(y + d / 2) + 14), n, font=g, fill=(200, 180, 200), anchor="mm")
    for d in DOORS: a, b, c, e = hole(d); D.line([X(a), Y(b), X(c), Y(e)], fill=(250, 210, 90), width=8)
    im.save(out, quality=90)


if __name__ == "__main__":
    b, one, area = check(); print("problems:", b or "none"); print("one way in:", one); print("%d rooms, %d doorways, %.0f m2" % (len(ROOMS), len(DOORS), area))
    if len(sys.argv) > 1: draw(sys.argv[1])
