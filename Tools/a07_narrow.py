"""
a07_narrow.py - the A-07 corridors made narrow (pure data + maths, no unreal).

The blockout's corridors were 4-9 m wide. This moves their long walls in to about 2 m (the utility tunnel to
3 m) and lets the rooms either side grow into the space, the way real service corridors are built. It is a
1D warp across each corridor: the old wall line maps onto the new one (the whole wall thickness moves as
one), the door jambs at the corridor ends map to just inside the new walls, the middle is squeezed and
everything further than a wall thickness outside the old walls is left where it was.

Everything that feeds the shell, dress, expansion and exterior passes goes through it, in OLD coordinates:
the blockout records (Tools/build_photoreal_a07_ue59.py: plan_shell), the zone tables, the expansion layout's
ground data (a07_expansion_layout.py applies it to itself), the story spots, and once in the editor the
live gameplay actors (doors, pickups, mission devices, decals, bodies, audio volumes): those get NARROW_TAG
so a second run never moves them twice.

Units: UE cm, +X east, +Y north. Only the ground storey (z -100..450) is warped; the upper floor and the
sub-level corridors are narrow in the layout data itself.
"""

NARROW_TAG = "AH_NarrowV1"
WALL_HALF = 14.0        # half the blockout wall thickness: the band that moves rigidly
FADE = 20.0             # beyond the old wall band the warp fades out over this (rooms keep their props)
Z_RANGE = (-100.0, 450.0)

# name, along axis ("x" = corridor runs along X, warp is across Y), along span (old coords, the centre of a
# box must be inside it), old side lines (lo, hi), new side lines (lo, hi), end-door jamb half width
# (old -> new, measured from the centre) or None
CORRIDORS = [
    ("AdminHall", "x", (-20.0, 3995.0), (-205.0, 205.0), (-110.0, 110.0), (150.0, 90.0)),
    ("Link", "x", (3995.0, 4720.0), (-230.0, 230.0), (-110.0, 110.0), (187.0, 91.0)),
    ("Spine", "x", (5990.0, 7410.0), (-230.0, 230.0), (-110.0, 110.0), (187.0, 91.0)),
    ("Tunnel", "x", (13190.0, 15310.0), (-1350.0, -450.0), (-1050.0, -750.0), (175.0, 125.0)),
    # the staff wing (a07_expansion_layout.py, old coords): the corridor north from the Link ...
    ("StaffLink", "y", (260.0, 1520.0), (4000.0, 4400.0), (4110.0, 4330.0), None),
    # ... and the staff hall
    ("StaffHall", "x", (4130.0, 6240.0), (1500.0, 1900.0), (1590.0, 1810.0), None),
]


def _knots(c):
    name, along, span, (olo, ohi), (nlo, nhi), jamb = c
    oc, nc = (olo + ohi) * 0.5, (nlo + nhi) * 0.5
    w = WALL_HALF
    k = [(olo - w - FADE, olo - w - FADE), (olo - w, nlo - w), (olo + w, nlo + w)]
    inner = []
    if jamb is not None:
        jo, jn = jamb
        inner += [(oc - jo, nc - jn)]
    kk = 0.35 * ((nhi - nlo) * 0.5 - w)
    if jamb is not None:
        kk = min(kk, 0.6 * jamb[1])
    inner += [(oc - kk, nc - kk), (oc + kk, nc + kk)]
    if jamb is not None:
        inner += [(oc + jamb[0], nc + jamb[1])]
    k += inner
    k += [(ohi - w, nhi - w), (ohi + w, nhi + w), (ohi + w + FADE, ohi + w + FADE)]
    for (a0, b0), (a1, b1) in zip(k[:-1], k[1:]):
        assert a1 > a0 and b1 >= b0, "%s: warp knots not increasing" % name
    return k


def _point_knots(c):
    """Points (props, pickups, bodies) keep their place relative to the walls: linear between the inner faces."""
    name, along, span, (olo, ohi), (nlo, nhi), jamb = c
    w = WALL_HALF
    return [(olo - w - FADE, olo - w - FADE), (olo - w, nlo - w), (olo + w, nlo + w),
            (ohi - w, nhi - w), (ohi + w, nhi + w), (ohi + w + FADE, ohi + w + FADE)]


_K = {c[0]: _knots(c) for c in CORRIDORS}
_KP = {c[0]: _point_knots(c) for c in CORRIDORS}


def lateral(c, v, points=False):
    """v (across the corridor, old) -> new. points=True: the plain inner-face to inner-face squeeze."""
    k = (_KP if points else _K)[c[0]]
    if v <= k[0][0] or v >= k[-1][0]:
        return v
    for (a0, b0), (a1, b1) in zip(k[:-1], k[1:]):
        if a0 <= v <= a1:
            return b0 + (v - a0) * (b1 - b0) / (a1 - a0)
    return v


def _ix(c):
    """(index of the along axis, index of the lateral axis)."""
    return (0, 1) if c[1] == "x" else (1, 0)


def _hits(c, p, z=0.0):
    if not (Z_RANGE[0] <= z <= Z_RANGE[1]):
        return False
    ia, il = _ix(c)
    if not (c[2][0] <= p[ia] <= c[2][1]):
        return False
    k = _K[c[0]]
    return k[0][0] < p[il] < k[-1][0]


def map_point(x, y, z=0.0, half=(0.0, 0.0)):
    """A point (a door, a prop, a light) moves with the warp of every corridor it is in. half: the thing's
    half size (x, y): a prop that was inside the corridor is kept clear of the new walls."""
    p = [x, y]
    for c in CORRIDORS:
        if _hits(c, (x, y), z):
            ia, il = _ix(c)
            v = p[il]
            n = lateral(c, v, points=True)
            (olo, ohi), (nlo, nhi) = c[3], c[4]
            if olo + WALL_HALF < v < ohi - WALL_HALF and half[il] > 0.0:
                lo_ok, hi_ok = nlo + WALL_HALF + half[il] + 2.0, nhi - WALL_HALF - half[il] - 2.0
                n = min(max(n, lo_ok), hi_ok) if lo_ok <= hi_ok else (nlo + nhi) * 0.5
            p[il] = n
    return p[0], p[1]


def spans_corridor(lo, hi):
    """True when a box reaches across a narrowed corridor's middle (a slab, an audio volume): it is squeezed
    with the corridor instead of moved."""
    cx, cy = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5
    for c in CORRIDORS:
        ia, il = _ix(c)
        if not (c[2][0] <= (cx, cy)[ia] <= c[2][1]):
            continue
        mid = (c[3][0] + c[3][1]) * 0.5
        if lo[il] < mid < hi[il] and hi[il] - lo[il] > 0.6 * (c[3][1] - c[3][0]):
            return True
    return False


def map_box(lo, hi):
    """A blockout box (wall, header, zone): each side moves on its own, so walls stretch to the new lines."""
    lo, hi = list(lo), list(hi)
    cx, cy = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5
    cz = (lo[2] + hi[2]) * 0.5 if len(lo) > 2 else 0.0
    if len(lo) > 2 and lo[2] > Z_RANGE[1]:
        return lo, hi
    for c in CORRIDORS:
        ia, il = _ix(c)
        if not (c[2][0] <= (cx, cy)[ia] <= c[2][1]):
            continue
        k = _K[c[0]]
        if hi[il] <= k[0][0] or lo[il] >= k[-1][0]:
            continue
        a, b = lateral(c, lo[il]), lateral(c, hi[il])
        lo[il], hi[il] = min(a, b), max(a, b)
    return lo, hi


def map_zone(z):
    """(name, x0, x1, y0, y1, ...) -> the same with the warped bounds."""
    lo, hi = map_box([z[1], z[3]], [z[2], z[4]])
    return (z[0], round(lo[0], 2), round(hi[0], 2), round(lo[1], 2), round(hi[1], 2)) + tuple(z[5:])


def map_wall(axis, line, a, b):
    """A wall line tuple (axis, line, a, b) as a thin box."""
    t = WALL_HALF
    if axis == "x":
        lo, hi = map_box([a, line - t], [b, line + t])
        return axis, round((lo[1] + hi[1]) * 0.5, 2), round(lo[0], 2), round(hi[0], 2)
    lo, hi = map_box([line - t, a], [line + t, b])
    return axis, round((lo[0] + hi[0]) * 0.5, 2), round(lo[1], 2), round(hi[1], 2)


def map_cut(axis, line, a, b, *rest):
    """A doorway cut (axis, line, a, b, header): the line moves like a wall, the ends like points on it."""
    _, nl, _, _ = map_wall(axis, line, a, b)
    if axis == "x":
        pa, pb = map_point(a, line)[0], map_point(b, line)[0]
    else:
        pa, pb = map_point(line, a)[1], map_point(line, b)[1]
    return (axis, nl, round(min(pa, pb), 2), round(max(pa, pb), 2)) + tuple(rest)


def end_door_width(x, y, yaw, width):
    """New AHDoor width for a door across a narrowed corridor's end (None: not one / unchanged)."""
    for c in CORRIDORS:
        if c[5] is None or not _hits(c, (x, y)):
            continue
        ia, il = _ix(c)
        across = abs(((yaw + 90.0) % 180.0) - 90.0) < 45.0      # yaw 0: the leaves span world Y
        if (il == 1) != across:
            continue                                              # a side door in a corridor wall
        p = (x, y)[il]
        half = width * 0.5 + 8.0                                  # AHDoor: jambs outside Width/2 + 8
        new_half = abs(lateral(c, p + half) - lateral(c, p))
        w = round(2.0 * new_half - 16.0, 1)
        return w if w < width - 2.0 else None
    return None


if __name__ == "__main__":
    for c in CORRIDORS:
        print(c[0], [(round(a), round(b)) for a, b in _K[c[0]]])
    print(map_point(720, 205), map_point(7150, -230), map_point(14450, -1350), map_point(4220, 230))
    print(map_wall("x", 205, 0, 600), map_wall("y", 1300, 205, 1500), map_wall("y", 4000, 190, 1500))
    print(end_door_width(0, 0, 0, 284), end_door_width(15300, -900, 0, 350))
