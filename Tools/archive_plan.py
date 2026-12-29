"""archive_plan.py - the second floor, "the archive": where they kept the anomalies. Rooms in metres (x east, y north), what joins to what.   python Tools/archive_plan.py [out.jpg]
Same rules as quarters_plan.py (and its geometry): multiples of 2 m, nothing overlaps, you can get everywhere and mostly by two ways."""
import collections
import inspect
import os
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import farm_plan as _F
import quarters_plan as _Q

# name: x, y, w, d, ceiling height, label, note
ROOMS = collections.OrderedDict(
    arrival=(0, 32, 10, 8, 3.4, "Accessions", "the lift you came in"),
    register=(10, 28, 14, 16, 4.0, "The register", "a lamp for every door"),
    stack=(24, 30, 60, 12, 12.0, "The stack", "a hundred vault doors, three storeys of them. Most are shut"),
    lane=(24, 42, 20, 22, 7.0, "Vault 9: a lane at night", "Black Shuck"),
    farmhouse=(44, 42, 16, 22, 3.0, "Vault 31: a farmhouse", "Rawhead"),
    wood=(60, 42, 24, 22, 9.0, "Vault 17: a wood", "the Caller"),
    theatre=(24, 14, 16, 16, 3.6, "Vault 5: where you woke", "the Fetch"),
    guards=(40, 14, 16, 16, 3.4, "Guardroom", "the Borrowed"),
    cage=(56, 14, 14, 16, 8.0, "Vault 40: a cage", "the Hush"),
    platform=(70, 14, 14, 16, 5.0, "Vault 0: a platform", "not on any map"),
    reading=(10, 44, 14, 22, 5.0, "Reading room", "the files, and yours"),
    index=(10, 12, 14, 16, 4.0, "Card index", "nine thousand drawers"),
    feeding=(84, 42, 14, 24, 4.0, "Feeding", "blood, bells, lamps: what each one likes"),
    weighing=(84, 12, 14, 18, 4.0, "Weighing room", "guards weigh one. He weighs two"),
    depart=(84, 30, 14, 12, 5.0, "Dispatch", "the lift up"),
    back_n=(24, 64, 60, 2, 2.4, "", ""), back_s=(24, 12, 60, 2, 2.4, "", ""),
)
VAULTS = ("lane", "farmhouse", "wood", "theatre", "cage", "platform")
# which two rooms, how wide the hole is (as farm_plan.py; 2.5 = a vault door, on the same 3 m as the shut ones), where along the shared wall
DOORS = [("arrival", "register", 1.8, .5), ("register", "stack", 4, .5), ("register", "reading", 1.8, .5), ("register", "index", 1.8, .5), ("stack", "depart", 4, .5),
         ("stack", "lane", 2.5, .52857), ("stack", "farmhouse", 2.5, .53704), ("stack", "wood", 2.5, .56977), ("stack", "theatre", 2.5, .46296), ("stack", "guards", 1.8, .60563), ("stack", "cage", 2.5, .63043), ("stack", "platform", 2.5, .45652),
         ("lane", "back_n", .9, .3), ("farmhouse", "back_n", .9, .7), ("wood", "back_n", .9, .6), ("theatre", "back_s", .9, .3), ("guards", "back_s", .9, .5), ("cage", "back_s", .9, .6),
         ("reading", "back_n", .9, .5), ("index", "back_s", .9, .5), ("feeding", "back_n", .9, .5), ("weighing", "back_s", .9, .5), ("depart", "feeding", 1.8, .5), ("depart", "weighing", 1.8, .5)]
for _f in (_Q.shared, _Q.hole, _F.check): exec(inspect.getsource(_f), globals())
SHUT = ("platform",)                       # nobody's found the way in yet: not built, and its door is one of the hundred
BUILT = [r for r in ROOMS if r not in SHUT]
OPEN = [d for d in DOORS if not set(d[:2]) & set(SHUT)]


def door_height(d):
    a, b, w, t = d
    return 2.9 if w == 2.5 else 2.05 if w < 1 else 2.3 if w < 3 else 3.5


def draw(out):
    from PIL import Image, ImageDraw, ImageFont
    S = 19; W, H = 102, 67; im = Image.new("RGB", (W * S, H * S), (30, 32, 34)); D = ImageDraw.Draw(im); X = lambda x: (x + 2) * S; Y = lambda y: (75.6 - y) * S
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Assets", "Fonts", "CrimsonText-SemiBold.ttf"); F = lambda s: ImageFont.truetype(path, s); bone, red = (232, 224, 204), (214, 72, 56)
    tint = dict(lane=(34, 44, 66), farmhouse=(78, 52, 34), wood=(34, 58, 42), theatre=(52, 78, 78), cage=(84, 80, 96), platform=(18, 18, 20), stack=(72, 74, 74), arrival=(96, 40, 34), depart=(96, 40, 34), guards=(70, 64, 48))
    for r, (x, y, w, d, h, l, n) in ROOMS.items():
        D.rectangle([X(x), Y(y + d), X(x + w), Y(y)], fill=tint.get(r, (52, 52, 52)), outline=bone, width=5 if r in VAULTS else 2)
    for k in range(20):                                                             # the doors nobody opens
        for y in (30, 42):
            x = 25.5 + 3 * k
            if any(b == e == y and min(a, c) - .6 < x < max(a, c) + .6 for a, b, c, e in map(hole, DOORS)): continue
            D.ellipse([X(x) - 9, Y(y) - 9, X(x) + 9, Y(y) + 9], outline=(140, 138, 128), width=2)
    for d in DOORS: a, b, c, e = hole(d); D.line([X(a), Y(b), X(c), Y(e)], fill=red if d[2] == 2.5 else (240, 206, 110), width=11 if d[2] == 2.5 else 8)
    for r, (x, y, w, d, h, l, n) in ROOMS.items():
        def lines(s, f):
            o = [""]
            for q in s.split():
                if f.getlength((o[-1] + " " + q).strip()) > (w - 1.2) * S: o.append("")
                o[-1] = (o[-1] + " " + q).strip()
            return o
        A, B = lines(l, F(30)), lines(n, F(30 if r in VAULTS + ("guards",) else 23)); cy = Y(y + d / 2) - 17 * len(A)
        for s in A: D.text((X(x + w / 2), cy), s, font=F(30), fill=bone, anchor="mm"); cy += 34
        for s in B: D.text((X(x + w / 2), cy), s, font=F(30 if r in VAULTS + ("guards",) else 23), fill=(240, 130, 110) if r in VAULTS + ("guards",) else (190, 184, 168), anchor="mm"); cy += 30
    D.text((X(0), Y(70.4)), "The archive", font=F(64), fill=bone, anchor="ls"); D.text((X(24), Y(70.4)), "Four of the vaults are standing open and empty. The lift won't move until three of them are back.", font=F(33), fill=bone, anchor="ls")
    D.text((X(24), Y(68.)), "Every door has a card that tells you how. Not all of the cards are true.", font=F(33), fill=(240, 130, 110), anchor="ls")
    D.line([X(0), Y(14), X(10), Y(14)], fill=bone, width=4); D.text((X(5), Y(12.7)), "10 metres", font=F(24), fill=bone, anchor="mm")
    im.save(out, quality=92)


if __name__ == "__main__":
    b, one, area = check(); print("problems:", b or "none"); print("one way in:", one); print("%d rooms, %d doorways, %.0f m2" % (len(ROOMS), len(DOORS), area))
    if len(sys.argv) > 1: draw(sys.argv[1])
