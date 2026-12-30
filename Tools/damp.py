"""damp.py - where the water comes through, and where it's cold.   python Tools/damp.py   counts it
Metres, x east, y north. damp_ue59.py puts it there."""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dressing as D

# one drip to so many square metres, and the rooms that aren't like that
EVERY = dict(hospital=34., quarters=95., farm=130., archive=90., lockdown=120.)
WET = dict(pool=1.6, washrooms=2.5, changing=2., laundry=2., plant=2.5, crawl_a=4., crawl_b=4., goods=1.5, back=1.6, promenade=.25, cinema=.4, dance=.4, chapel=.6, office=.4, tannoy=.4, common=.5, canteen=.7,
           wash=2.5, pump=2.5, tunnel_n=3.5, tunnel_s=3.5, cold=1.2, hall_a=.6, hall_b=.6, hall_c=.6, hall_d=.6, atrium=.4, control=.3, furnace=.3, smoke=.3, seeds=.4,
           stack=1.4, cage=2., platform=2.2, back_n=3.5, back_s=3.5, reading=.5, lane=0., farmhouse=.5, wood=0., theatre=.7, garden=0., backstage=.5, numbers=0., road=1.4, shaft=2.5, lock=1., turbine=1.2, loft=.5, porch=0.)
# half a freezer's a freezer to be stood in. The rest is what it's like under a hill with the heating off
COLD = dict(hospital={"*": .32}, quarters=dict(goods=.40, back=.38, crawl_a=.42, crawl_b=.42, plant=.0), farm=dict(cold=1., hanging=.85, butchery=.45, loading=.55, tunnel_n=.42, tunnel_s=.42, depart=.35),
            archive=dict(stack=.75, cage=.7, platform=.85, back_n=.6, back_s=.6, depart=.45, feeding=.4), lockdown=dict(road=.65, shaft=.85, lock=.75, turbine=.5, back_s=.6, gallery=.4, stores=.4))


def floor(name):
    F = D.floor(name); R = random.Random("damp " + name); drips, cold = [], []
    for r, (x0, y0, w, d, h, *_) in F.P.ROOMS.items():
        soft = F.style(r)[0] in D.SOFT; n = w * d / EVERY[name] * WET.get(r, 1.); n = int(n + R.random()); got = []
        here = [(q[1], q[2]) for q in F.all if x0 < q[1] < x0 + w and y0 < q[2] < y0 + d and q[3] < 2. and not q[0].startswith(F.skip)]
        for _ in range(60):
            if len(got) >= n: break
            e = min(.55, w * .28, d * .28); x, y = x0 + R.uniform(e, w - e), y0 + R.uniform(e, d - e)
            if min((math.hypot(x - a, y - b) for a, b in here), default=9.) < .8 or min((math.hypot(x - a, y - b) for a, b in got), default=9.) < 2.6: continue
            got.append((x, y)); drips.append(dict(at=(x, y, h), every=R.choice((R.uniform(1.1, 2.), R.uniform(2., 4.5), R.uniform(3., 9.))), puddle=R.uniform(.28, .62) * (1. if min(w, d) > 2.6 else .7), soft=soft))
        c = COLD[name].get(r, COLD[name].get("*", 0))
        if c: cold.append(dict(at=(x0 + w / 2, y0 + d / 2, h / 2), half=(w / 2, d / 2, h / 2 + .5), cold=c))
    return drips, cold


if __name__ == "__main__":
    for f in sys.argv[1:] or EVERY: a, b = floor(f); print(f, len(a), "drips,", sum(q["soft"] for q in a), "on carpet;", len(b), "cold places")
