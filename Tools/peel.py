"""peel.py - where paint's coming off, and wallpaper. Works it out from a floor's plan (dressing.py knows it); peel_ue59.py puts it there.   python Tools/peel.py quarters   counts it
Metres, x east, y north. Never by a door (it'd be rubbed off), never behind anything that's on the wall, and always with some of it on the floor underneath."""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ceilings
import dressing as D

PAINT = ("h_plaster", "q_plaster", "q_white", "l_block", "q_ceiling")
PAPER = ("q_paper_a", "q_paper_b")
OVER = ("q_plaster", "q_white", "q_concrete", "q_ceiling")                   # ceilings that somebody painted once
WIDE = dict(Wall_A=(.30, .45), Wall_B=(.55, .36), Wall_C=(.24, .62), Wall_D=(.18, .19), Wall_E=(.62, .56), Wall_F=(.72, .22), Paper_A=(.28, .64), Paper_B=(.30, .58), Paper_C=(.18, .36), Paper_D=(.28, .28), Paper_E=(.32, 1.08))
# one every so many metres of wall, one every so many square metres of ceiling. Some places are kept up better than others, and some are wetter
MUCH = dict(hospital=(2.6, 0), quarters=(5.2, 24), farm=(4., 42), archive=(3.8, 26), lockdown=(4.2, 26))
ROOMS = dict(promenade=.35, arrival=.6, departure=.6, control=.6, lane=0., farmhouse=.3, garden=0., numbers=0., porch=0., gallery=.4, pool=1.8, washrooms=1.6, changing=1.4, laundry=1.4, crawl_a=0., crawl_b=0., wash=1.4, pump=1.4)


def floor(name):
    F = D.floor(name); R = random.Random("peel " + name); O = []; T = F.inset; every, over = MUCH[name]
    def put(mesh, p, x, z, look, size=1., pick=True): O.append(dict(mesh=mesh, at=p, x=x, z=z, look=look, size=size, snap=pick))
    for r, (x0, y0, w, d, h, *_) in F.P.ROOMS.items():
        much = ROOMS.get(r, 1.)
        if not much: continue
        fl, low, rail, up, ceiling = F.style(r)[:5]; look = up if rail < h - .4 else low; base = rail + .12 if rail < h - .4 else .25; H = F.holes(r, x0, y0, w, d); soft = fl in D.SOFT
        here = [q for q in F.all if x0 - .05 < q[1] < x0 + w + .05 and y0 - .05 < q[2] < y0 + d + .05 and not q[0].startswith(F.skip)]
        for side, n in D.NORMAL.items():
            L = w if side in "sn" else d; along = (n[1], -n[0], 0)
            def at(a, z, out=0.): return (x0 + a, y0 + (T + out if side == "s" else d - T - out), z) if side in "sn" else (x0 + (T + out if side == "w" else w - T - out), y0 + a, z)
            on = [((q[1] - x0 if side in "sn" else q[2] - y0), q[3]) for q in here if abs((q[2] - at(0, 0)[1]) if side in "sn" else (q[1] - at(0, 0)[0])) < .5]
            if look not in PAINT + PAPER: continue
            a = every / much * R.uniform(.2, .9)
            while a < L - .35:
                if look in PAPER: k = R.choice(("Paper_A", "Paper_A", "Paper_B", "Paper_C", "Paper_D", "Paper_D", "Paper_E")); z = h - .10; q = 1.; hw, hh = WIDE[k]; lo, hi = z - hh * (1. if k == "Paper_D" else 1.7), z
                else:
                    k = R.choice(("Wall_A", "Wall_D", "Wall_D") if name == "hospital" else ("Wall_A", "Wall_B", "Wall_C", "Wall_D", "Wall_D", "Wall_E", "Wall_F")); hw, hh = WIDE[k]; q = R.uniform(.75, 1.2)
                    if h - .05 - base < 2.1 * hh * q: k, q = "Wall_D", R.uniform(.9, 1.4); hw, hh = WIDE[k]
                    # damp comes down from the top and up from the bottom: the middle of a wall's the last to go
                    lo, hi = base + hh * q, h - .12 - hh * q; z = hi - (hi - lo) * R.random() ** 1.6 if R.random() < .65 or base > .5 else lo + (hi - lo) * R.random() ** 2.
                    if hi < lo: a += every / much; continue
                    if h > 4.5: z = min(z, R.uniform(1.2, 4.2))
                    lo, hi = z - hh * q, z + hh * q
                hw *= q; ok = hw + .06 < a < L - hw - .06 and not any(p - hw - .1 < a < e + hw + .1 and lo < t + .1 for p, e, t in H[side]) and not any(abs(a - b) < hw + .30 and lo - .5 < c < hi + .35 for b, c in on)
                if ok:
                    put(k, at(a, z), along, n, look, q)
                    if R.random() < .7: put("Litter_" + (R.choice("AABC") if look in PAINT else "B"), at(a + R.uniform(-.1, .1), .002, .02), along, (0, 0, 1), look, R.uniform(.8, 1.15) * (1. if hw > .2 else .7))
                a += every / much * R.uniform(.45, 1.6)
        if over and ceiling in OVER and ceiling != ceilings.HUNG and h < 6.5:
            for _ in range(int(w * d / over * much + R.random())):
                k = R.choice(("Over_A", "Over_B", "Over_B", "Over_C")); m = .95 if k == "Over_C" else .7
                if w < 2 * m + .1 or d < 2 * m + .1:
                    if min(w, d) < 1.3: continue
                    k, m = "Over_B", .5
                x, y, t = x0 + R.uniform(m, w - m), y0 + R.uniform(m, d - m), R.uniform(0, 6.283); lamp = any(math.hypot(q[1] - x, q[2] - y) < m + .5 and q[3] > h - .6 for q in here)
                if lamp: continue
                put(k, (x, y, h), (math.cos(t), math.sin(t), 0), (0, 0, -1), ceiling, R.uniform(.8, 1.15))
                for _ in range(1): t = R.uniform(0, 6.283); put("Litter_" + R.choice("AC"), (x + R.uniform(-.3, .3), y + R.uniform(-.3, .3), .002), (math.cos(t), math.sin(t), 0), (0, 0, 1), ceiling, R.uniform(.9, 1.3))
    return O


if __name__ == "__main__":
    import collections
    for f in sys.argv[1:] or MUCH:
        O = floor(f); print(f, len(O), dict(collections.Counter(o["mesh"].split("_")[0] for o in O)), dict(collections.Counter(o["look"] for o in O)))
