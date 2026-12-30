"""ceilings.py - which panels of a hung ceiling are gone. Pure Python: the shells (quarters_rooms.py) cut the holes, and dressing.py puts what fell out of them on the floor. Panels are .6 m, counted from the room's corner."""
import importlib
import math
import random

HUNG, SIZE, ABOVE = "q_ceiling", .6, .46                                    # what it's made of, a panel, how far up it is to the real one
HOW_MANY = dict(quarters=.035, farm=.03, archive=.045, lockdown=.045)       # of them
_kept = {}


def gone(floor, r, w, d, h, x0, y0):
    """[(i, j, what's left: 0 nothing, 1 a bit of it hanging)]"""
    if (floor, r) in _kept: return _kept[floor, r]
    R = random.Random("ceiling %s %s" % (floor, r)); W, D = int(w / SIZE), int(d / SIZE); n = W * D * HOW_MANY.get(floor, 0); n = int(n + R.random()); busy = []
    if n and W > 1 and D > 1:
        import furnish
        S, M = furnish._sizes()
        for q in importlib.import_module(floor + "_layout").props():
            if q[3] > .8 and x0 < q[1] < x0 + w and y0 < q[2] < y0 + d:
                b = furnish._box(floor, S, M, q); busy.append((min(p[0] for p in b[0]) - x0, min(p[1] for p in b[0]) - y0, max(p[0] for p in b[0]) - x0, max(p[1] for p in b[0]) - y0) if b and b[2] > h - .5 else (q[1] - x0 - .4, q[2] - y0 - .4, q[1] - x0 + .4, q[2] - y0 + .4) if q[3] > h - .5 else (-9, -9, -9, -9))
    o, tries = {}, 0
    while len(o) < n and tries < 60 and W > 1 and D > 1:
        tries += 1; i, j = R.randrange(W), R.randrange(D); size = R.choice((1, 1, 2, 3, 5))            # they go in patches: whatever was dripping didn't stop at one
        for _ in range(size):
            a, b = i * SIZE, j * SIZE
            if 0 <= i < W and 0 <= j < D and a > .02 and b > .02 and not any(p < a + SIZE + .06 and q > a - .06 and s < b + SIZE + .06 and t > b - .06 for p, s, q, t in busy): o[i, j] = 1 if R.random() < .30 else 0
            i, j = i + R.choice((-1, 0, 1)), j + R.choice((-1, 0, 1))
    _kept[floor, r] = [(i, j, k) for (i, j), k in sorted(o.items())]
    return _kept[floor, r]


def lines(L): return [k * SIZE for k in range(1, int(math.ceil(L / SIZE - 1e-6))) if .07 < k * SIZE < L - .07]
