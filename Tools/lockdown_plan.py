"""lockdown_plan.py - the first floor, "lockdown": where they sealed it, from the inside. Rooms in metres (x east, y north), what joins to what.   python Tools/lockdown_plan.py [out.jpg]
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
    garden=(0, 20, 26, 28, 9.0, "The garden", "grass, a blue sky, birds. It's painted"),
    backstage=(26, 12, 2, 50, 8.0, "", ""),
    road=(28, 30, 44, 8, 6.0, "The main road", "shutters every ten metres, and you've got the switches"),
    exchange=(28, 38, 14, 14, 4.0, "The exchange", "the phones ring as you pass"),
    control=(42, 38, 16, 14, 5.0, "Control", "shutters, floodlights, sprinklers, guns"),
    quarantine=(58, 38, 14, 18, 4.0, "Quarantine", "Patient Zero"),
    shaft=(28, 52, 14, 10, 14.0, "The speaker shaft", "the Announcer"),
    loft=(42, 52, 16, 8, 3.0, "Wire loft", "every speaker in the building"),
    barracks=(28, 14, 16, 16, 3.4, "Barracks", "the Wardens"),
    numbers=(44, 14, 10, 16, 3.4, "Numbers room", "a voice reading. One is yours"),
    armoury=(54, 14, 8, 16, 3.4, "Armoury", "take what you can carry"),
    stores=(62, 22, 10, 8, 3.4, "Stores", "things to block a door with"),
    turbine=(62, 6, 22, 16, 11.0, "Turbine hall", "the Omen, up in the roof"),
    lock=(72, 22, 28, 24, 12.0, "The lock", "the way out, and the siege. What you left behind comes up the lift"),
    gallery=(72, 46, 16, 14, 6.0, "The gallery", "the Lookers"),
    porch=(88, 46, 12, 14, 4.0, "The porch", "the Visitors. Don't let them in"),
    back_s=(28, 12, 34, 2, 2.4, "", ""),
)
FOES = ("quarantine", "shaft", "barracks", "turbine", "lock", "gallery", "porch")
# which two rooms, how wide the hole is, where along the shared wall
DOORS = [("garden", "backstage", .9, .30), ("garden", "backstage", 1.8, .62), ("backstage", "road", 4, .5), ("backstage", "exchange", .9, .5), ("backstage", "barracks", .9, .5), ("backstage", "back_s", .9, .5), ("backstage", "shaft", .9, .5),
         ("road", "exchange", 1.8, .5), ("road", "control", 1.8, .5), ("road", "quarantine", 1.8, .5), ("road", "barracks", 1.8, .5), ("road", "numbers", .9, .5), ("road", "armoury", .9, .5), ("road", "stores", 1.8, .5), ("road", "lock", 4, .5),
         ("exchange", "shaft", .9, .5), ("shaft", "loft", .9, .4), ("control", "loft", .9, .5), ("loft", "quarantine", .9, .5), ("quarantine", "gallery", 1.8, .5), ("gallery", "lock", 1.8, .5), ("gallery", "porch", 1.8, .5), ("porch", "lock", 1.8, .5),
         ("barracks", "back_s", .9, .5), ("numbers", "back_s", .9, .5), ("armoury", "back_s", .9, .5), ("turbine", "back_s", .9, .5), ("turbine", "stores", 1.8, .5), ("turbine", "lock", 1.8, .5), ("stores", "lock", .9, .5)]
for _f in (_Q.shared, _Q.hole, _F.check): exec(inspect.getsource(_f).replace("arrival", "garden").replace("depart", "lock"), globals())      # in at the garden, out at the lock
BUILT, OPEN = list(ROOMS), DOORS


def door_height(d):
    a, b, w, t = d
    return 2.05 if w < 1 else 2.3 if w < 3 else 4.4


SHUTTERS = [("West", 28.), ("Bay_B", 42.), ("Bay_C", 54.), ("Bay_D", 61.6), ("East", 72.)]      # across the main road, x. Bays: exchange and barracks; control and numbers; armoury; quarantine and stores
LIFT_IN, CARGO = 34., 92.                  # the lift you come in: on the garden's west wall, y. What you left behind's: on the lock's south wall, x; 6 wide, 5.2 high
OUT = (100, 34, 8)                         # the door: the middle of it, on the east wall, and how wide
# in the order most people will meet it
BEATS = [(13, 29.6, "garden"), (27, 40.4, "backstage"), (31, 34, "road"), (35, 40.6, "exchange"), (73.6, 9.6, "turbine"), (49, 16.4, "numbers"), (50, 40.8, "control"), (94, 28.4, "lock")]


def draw(out):
    from PIL import Image, ImageDraw, ImageFont
    S = 19; W, H = 106, 73; im = Image.new("RGB", (W * S, H * S), (30, 32, 34)); D = ImageDraw.Draw(im); X = lambda x: (x + 2) * S; Y = lambda y: (74. - y) * S
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Assets", "Fonts", "CrimsonText-SemiBold.ttf"); F = lambda s: ImageFont.truetype(path, s); bone, red = (232, 224, 204), (214, 72, 56)
    tint = dict(garden=(58, 98, 74), lock=(98, 42, 34), road=(72, 74, 74), control=(38, 62, 84), exchange=(78, 52, 34), turbine=(70, 64, 48), quarantine=(52, 78, 70), shaft=(18, 18, 20), loft=(34, 34, 38), gallery=(84, 80, 96), porch=(34, 44, 66))
    for r, (x, y, w, d, h, l, n) in ROOMS.items():
        D.rectangle([X(x), Y(y + d), X(x + w), Y(y)], fill=tint.get(r, (52, 52, 52)), outline=bone, width=5 if r in FOES else 2)
    for d in DOORS: a, b, c, e = hole(d); D.line([X(a), Y(b), X(c), Y(e)], fill=(240, 206, 110), width=8)
    D.line([X(OUT[0]), Y(OUT[1] - OUT[2] / 2), X(OUT[0]), Y(OUT[1] + OUT[2] / 2)], fill=red, width=20)
    for r, (x, y, w, d, h, l, n) in ROOMS.items():
        def lines(s, f):
            o = [""]
            for q in s.split():
                if f.getlength((o[-1] + " " + q).strip()) > (w - 1.0) * S: o.append("")
                o[-1] = (o[-1] + " " + q).strip()
            return o
        big = r in FOES; A, B = lines(l, F(30)), lines(n, F(26 if big else 23)); cy = Y(y + d / 2) - 17 * len(A)
        if r == "loft": cy += 6
        for s in A: D.text((X(x + w / 2), cy), s, font=F(30), fill=bone, anchor="mm"); cy += 34
        for s in B: D.text((X(x + w / 2), cy), s, font=F(26 if big else 23), fill=(240, 130, 110) if big else (190, 184, 168), anchor="mm"); cy += 28
    for k, (x, y, r) in enumerate(BEATS):
        D.ellipse([X(x) - 19, Y(y) - 19, X(x) + 19, Y(y) + 19], fill=(240, 206, 110)); D.text((X(x), Y(y) - 1), str(k + 1), font=F(28), fill=(30, 32, 34), anchor="mm")
    D.text((X(0), Y(69.2)), "Lockdown", font=F(64), fill=bone, anchor="ls"); D.text((X(20), Y(69.2)), "The lift opens on a field, in the sun. You're out. You aren't.", font=F(33), fill=bone, anchor="ls")
    D.text((X(20), Y(66.6)), "Power, a code and an order open the big door. It takes four minutes, and everything hears it.", font=F(33), fill=(240, 130, 110), anchor="ls")
    D.line([X(0), Y(8), X(10), Y(8)], fill=bone, width=4); D.text((X(5), Y(6.7)), "10 metres", font=F(24), fill=bone, anchor="mm")
    im.save(out, quality=92)


if __name__ == "__main__":
    b, one, area = check(); print("problems:", b or "none"); print("one way in:", one); print("%d rooms, %d doorways, %.0f m2" % (len(ROOMS), len(DOORS), area))
    if len(sys.argv) > 1: draw(sys.argv[1])
