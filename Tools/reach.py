"""reach.py [floor ...]: can you get to it? Without Unreal: floods each floor round everything that stands on it, and says which doorways,
pickups and people it couldn't get to. Things up to 55 cm you step over, up to 136 cm you can climb: what needs a climb is only mentioned. They only step up 33 cm, and can't climb.
The plan's rooms and doors, the layout's props(), and the sizes in furnish_sizes.json. A picture of each with a folder as the first word: reach.py /tmp quarters"""
import importlib
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import furnish

K, BODY, STEP, CLIMB, THEIRS = 20, .30, .55, 1.36, .33              # squares to the metre, how wide you are, what you step up, what you climb, what they step up
SOFT = furnish.THROUGH + ("Strips", "Ground", "WoodGround", "LaneGround", "ShutterBox", "Farm", "Shut", "Garden", "Pool", "Tier", "Gantry", "Lift", "Sheeting", "h:swing")
LOOSE = ("h:chair", "h:chair_down", "Bin", "q:Bin", "LaundryTrolley", "q:LaundryTrolley", "h:trolley", "h:wheelchair", "h:low_table", "h:stool")


def flood(floor, out=None):
    S, M = furnish._sizes(); Y = importlib.import_module(floor + "_layout"); P = Y.P; R = P.ROOMS
    X0, Y0 = min(v[0] for v in R.values()) - 1, min(v[1] for v in R.values()) - 1; X1, Y1 = max(v[0] + v[2] for v in R.values()) + 1, max(v[1] + v[3] for v in R.values()) + 1
    W, H = int((X1 - X0) * K), int((Y1 - Y0) * K); gx = X0 + (np.arange(W) + .5) / K; gy = Y0 + (np.arange(H) + .5) / K
    free = np.zeros((H, W), bool); wall = .07
    for v in R.values(): free |= ((gx > v[0] + wall) & (gx < v[0] + v[2] - wall))[None, :] & ((gy > v[1] + wall) & (gy < v[1] + v[3] - wall))[:, None]
    holes = []
    for d in P.DOORS:
        ax, ay, bx, by = P.hole(d); lo, hi = (min(ax, bx), min(ay, by)), (max(ax, bx), max(ay, by)); e = .10; along = abs(ay - by) < .01
        free |= ((gx > lo[0] - (0 if along else e)) & (gx < hi[0] + (0 if along else e)))[None, :] & ((gy > lo[1] - (e if along else 0)) & (gy < hi[1] + (e if along else 0)))[:, None]; holes.append((d, (ax + bx) / 2, (ay + by) / 2, along))
    hard, high, low = np.zeros_like(free), np.zeros_like(free), np.zeros_like(free)
    import clutter
    for q, b in [(q, furnish._box(floor, S, M, q)) for q in Y.props()] + [(("(clutter)",), b) for b in clutter.boxes(floor)]:
        if not b or q[0].startswith(SOFT) or q[0].startswith(LOOSE) or b[1] > 1.5 or b[2] < THEIRS or b[2] - b[1] < .04: continue
        p = np.array(b[0]); i0, i1 = np.clip(((p[:, 0].min() - X0) * K, (p[:, 0].max() - X0) * K + 2), 0, W).astype(int); j0, j1 = np.clip(((p[:, 1].min() - Y0) * K, (p[:, 1].max() - Y0) * K + 2), 0, H).astype(int)
        x, y = np.meshgrid(gx[i0:i1], gy[j0:j1]); s = np.stack([(p[(k + 1) % 4][0] - p[k][0]) * (y - p[k][1]) - (p[(k + 1) % 4][1] - p[k][1]) * (x - p[k][0]) for k in range(4)]); inside = (s.min(0) >= 0) | (s.max(0) <= 0)
        (low if b[2] < STEP else high if b[2] <= CLIMB and b[1] < .3 else hard)[j0:j1, i0:i1] |= inside
    from scipy import ndimage as nd
    n = int(BODY * K); disc = np.hypot(*np.mgrid[-n:n + 1, -n:n + 1]) <= BODY * K
    def fill(solid):
        ok = ~nd.binary_dilation(solid | ~free, disc); lab, _ = nd.label(ok); n = np.bincount(lab.ravel()); n[0] = 0; return lab == n.argmax()      # the biggest piece is where you are
    walk, climb, them = fill(hard | high), fill(hard), fill(hard | high | low); bad = 0
    def close(m, x, y, r):
        n = int(r * K); j, i = int((y - Y0) * K), int((x - X0) * K); a = m[max(0, j - n):j + n + 1, max(0, i - n):i + n + 1]
        if not a.any(): return False
        q = np.argwhere(a); q = q + [max(0, j - n) - j, max(0, i - n) - i]; return np.hypot(*q.T).min() <= n
    def say(what, x, y, r, theirs=False):
        nonlocal bad
        if theirs:
            if not close(them, x, y, r): bad += 1; print("  %s: the %s at %.1f %.1f can't get out" % (floor, what, x, y))
            return
        if close(walk, x, y, r): return
        c = close(climb, x, y, r); bad += not c; print("  %s: %s at %.1f %.1f %s" % (floor, what, x, y, "wants a climb" if c else "can't be got to"))
    for d, x, y, along in holes:
        for s in (-1, 1): say("this side of %s > %s" % d[:2], x + (0 if along else s * .55), y + (s * .55 if along else 0), .30)
    for q in getattr(Y, "PICKUPS", ()): say("a " + q[0].lower(), q[1], q[2], 1.25) if q[3] < 2 else None
    for kind, who in list((getattr(Y, "FOES", {}) or {}).items()) + [(k[:-1].title(), getattr(Y, k, ())) for k in ("RESIDENTS", "WARDENS")]:
        for q in who: say(kind, q[0], q[1], .5, True)
        for q in who:
            for x, y in q[3] if len(q) > 3 else (): say(kind + "'s round", x, y, .5, True)
    print("%s: %d of %d doorways' sides and things out of reach" % (floor, bad, 2 * len(holes) + len(getattr(Y, "PICKUPS", ()))))
    if out:
        from PIL import Image
        im = np.zeros((H, W, 3), np.uint8); im[free] = (70, 70, 74); im[climb] = (120, 110, 60); im[walk] = (60, 120, 70); im[high & free] = (190, 150, 70); im[low & free] = (110, 120, 170); im[hard & free] = (150, 60, 50); Image.fromarray(im[::-1]).resize((W, H)).save(os.path.join(out, "reach_%s.png" % floor))
    return bad


if __name__ == "__main__":
    a = sys.argv[1:]; out = a.pop(0) if a and os.path.isdir(a[0]) else None
    sys.exit(sum(flood(f, out) for f in (a or ("quarters", "farm", "archive", "lockdown"))) > 0)
