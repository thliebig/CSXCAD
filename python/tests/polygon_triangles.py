"""Polygons that are hard to triangulate, checked against IsInside().

POLYGONS holds the polygons, check_polygon() compares the triangles of GetTriangles() with
IsInside(), the non-zero winding they have to follow, and IsInside() with a winding number of its
own:
- random points in the box: a point inside lies in exactly one triangle (none: a gap, more: an
  overlap), a point outside in none
- no triangle turned against the normal (but flat ones)
- a simple polygon: n-2 triangles (n without repeated points) and its shoelace area
- IsInside() against the winding number counted here, at the random points and right next to
  every vertex (where a ray through a vertex is easy to count wrong); every vertex is inside
check_linpoly() and check_rotpoly() extrude the polygon and turn it (by 90 degree and a full turn):
closed surfaces (edges paired by position) with the volume of the polygon's area, and of Pappus. A
polygon with its points on a line gives sheets instead (check_line()): the segment between the two
points furthest apart, extruded and turned, with its area.

fuzzed() makes random polygons of the kinds that find rounding trouble.

test_Triangles.py checks every polygon here and a few fuzzed ones. Add a polygon that gives trouble
to POLYGONS; while it still fails, mark it with known='<the reason>', and the test reports it as
skipped until it passes.

From the command line (the PNGs need matplotlib):

    python3 polygon_triangles.py                     # a table of all polygons here
    python3 polygon_triangles.py star keyhole        # only these
    python3 polygon_triangles.py --png out           # also out/gallery.png and a PNG per polygon
    python3 polygon_triangles.py --xml model.xml     # the polygons of a structure instead
    python3 polygon_triangles.py --fuzz 1000         # 1000 fuzzed polygons of each kind instead

With --xml every polygon, linear and rotational polygon is checked in its own plane, by its points;
transformations are left out. --fuzz lists only the polygons that fail (--seed for other ones). The
exit code is 1 if a polygon fails that is not marked as known.
"""
import argparse
import math
import os
import sys
import time

import numpy as np

from CSXCAD import ContinuousStructure
from CSXCAD.CSPrimitives import CSPrimPolygon


def _ring(*pts):
    a = np.array(pts, float)
    return a[:, 0], a[:, 1]


def _circle(n, r=1.0, c=(0, 0), cw=False):
    t = 2*np.pi*np.arange(n)/n
    if cw:
        t = -t
    return c[0] + r*np.cos(t), c[1] + r*np.sin(t)


def _star(k, r_in=0.35):
    t = np.pi*np.arange(2*k)/k
    r = np.where(np.arange(2*k) % 2 == 0, 1.0, r_in)
    return r*np.cos(t), r*np.sin(t)


def _comb(teeth, depth=1.0, width=0.5):
    x, y = [0.0, (2*teeth - 1)*width, (2*teeth - 1)*width], [0.0, 0.0, 0.3]
    for i in reversed(range(teeth)):
        x0 = 2*i*width
        x += [x0 + width, x0 + width, x0, x0]
        y += [0.3, 0.3 + depth, 0.3 + depth, 0.3]
    return np.array(x[:-1]), np.array(y[:-1])


def _sawtooth(teeth):
    x, y = [0.0, float(teeth)], [0.0, 0.0]
    for i in range(teeth, 0, -1):
        x += [float(i), i - 0.5]
        y += [1.0, 1.5]
    return np.array(x + [0.0]), np.array(y + [1.0])


def _spiral(turns=2.5, n=200, w=0.12):
    t = np.linspace(0.3, 2*np.pi*turns, n)
    r = 0.15*t
    p = np.r_[np.c_[(r + w)*np.cos(t), (r + w)*np.sin(t)], np.c_[r*np.cos(t), r*np.sin(t)][::-1]]
    return p[:, 0], p[:, 1]


def _blob(n, seed=1):
    rng = np.random.RandomState(seed)
    t = 2*np.pi*np.arange(n)/n
    r = 1.0 + sum(0.08/k*np.cos(k*t + rng.uniform(0, 2*np.pi)) for k in range(2, 9))
    return r*np.cos(t), r*np.sin(t)


def _keyholed(outer, holes, at, nearest=True):
    """holes joined to the outline by a bridge: from outline point at[i] to the hole's nearest point
    (its first one if not nearest), around the hole and back, as layout tools write a polygon with
    holes; a hole may be such a polygon itself"""
    ox, oy = (list(c) for c in outer)
    for (hx, hy), i in sorted(zip(holes, at), key=lambda h: -h[1]):
        k = int(np.argmin((np.asarray(hx) - ox[i])**2 + (np.asarray(hy) - oy[i])**2)) if nearest else 0
        hx, hy = list(np.roll(hx, -k)), list(np.roll(hy, -k))
        ox[i + 1:i + 1] = hx + [hx[0], ox[i]]
        oy[i + 1:i + 1] = hy + [hy[0], oy[i]]
    return np.array(ox), np.array(oy)


def _square(cx, cy, a, cw=False):
    x, y = _ring((cx - a, cy - a), (cx + a, cy - a), (cx + a, cy + a), (cx - a, cy + a))
    return (x[::-1], y[::-1]) if cw else (x, y)


def _ground_plane(cols, rows):
    """a plane with cols x rows square holes; in each column a hole hangs off the one below by a
    bridge, the lowest off the bottom edge"""
    ring = [(0.0, 0.0)]
    for c in range(cols):
        xm = 2.0*c + 1
        chain = None
        for r in reversed(range(rows)):
            y0, y1 = 1.0 + 2*r, 1.6 + 2*r
            hole = [(xm, y0), (xm - 0.5, y0), (xm - 0.5, y1), (xm, y1), (xm + 0.5, y1), (xm + 0.5, y0)]   # clockwise
            if chain is not None:
                hole = hole[:4] + chain + [chain[0], hole[3]] + hole[4:]
            chain = hole
        ring += [(xm, 0.0)] + chain + [chain[0], (xm, 0.0)]
    ring += [(2.0*cols, 0.0), (2.0*cols, 2.0*rows + 1), (0.0, 2.0*rows + 1)]
    return _ring(*ring)


def _star_polygon(n, step):
    t = np.pi/2 + 2*np.pi*step*np.arange(n)/n
    return np.cos(t), np.sin(t)


def _random(n, seed):
    """n random points in random order: edges crossing everywhere"""
    p = np.random.RandomState(seed).uniform(0, 1, (n, 2))
    return p[:, 0], p[:, 1]


def _polygon(x, y, simple=True, known=None):
    return dict(x=np.asarray(x, float), y=np.asarray(y, float), simple=simple, known=known)


_outline = _ring((0, 0), (10, 0), (10, 6), (0, 6))
_square_hole = _ring((2, 2), (2, 4), (4, 4), (4, 2))
_round_hole = _circle(24, 1.2, (7, 3), cw=True)
_coil_t = np.linspace(0, 4*np.pi, 400, endpoint=False)

POLYGONS = {
    # simple
    'square': _polygon(*_ring((0, 0), (1, 0), (1, 1), (0, 1))),
    'dart': _polygon(*_ring((0, 0), (2, 1), (0, 2), (0.6, 1))),
    'comb': _polygon(*_comb(8)),
    'star': _polygon(*_star(12)),
    'star clockwise': _polygon(_star(12)[0][::-1], _star(12)[1][::-1]),
    'sawtooth': _polygon(*_sawtooth(20)),
    'thin C': _polygon(*_ring((0, 0), (1, 0), (1, 0.02), (0.02, 0.02), (0.02, 0.98), (1, 0.98), (1, 1), (0, 1))),
    'spiral': _polygon(*_spiral()),
    'points on the edges': _polygon(np.r_[np.linspace(0, 1, 11)[:-1], np.ones(10), np.linspace(1, 0, 11)[:-1], np.zeros(10)],
                                    np.r_[np.zeros(10), np.linspace(0, 1, 11)[:-1], np.ones(10), np.linspace(1, 0, 11)[:-1]]),
    'repeated points': _polygon(*_ring((0, 0), (0, 0), (1, 0), (1, 0), (1, 1), (0.5, 1.5), (0, 1), (0, 0))),
    'sliver': _polygon(*_ring((0, 0), (1000, 0), (1000, 0.001), (500, 0.0005), (0, 0.001))),
    'nearly straight dent': _polygon(*_ring((0, 0), (1, 0), (1, 1), (0.5, 1 - 1e-12), (0, 1))),
    'nearly repeated point': _polygon(*_ring((0, 0), (1, 0), (1 + 1e-14, 1e-14), (1, 1), (0, 1))),
    'tiny, far out': _polygon(*_ring((1e5, 1e5), (1e5 + 1e-3, 1e5), (1e5 + 1e-3, 1e5 + 1e-3), (1e5, 1e5 + 1e-3))),
    'star, far out': _polygon(_star(12)[0] + 1e6, _star(12)[1] + 1e6),
    'blob': _polygon(*_blob(2000)),
    # touching edges: weakly simple
    'keyhole': _polygon([0, 0, 10, 10, 0, 0, 4, 4, 6, 6, 4, 4], [5, 0, 0, 10, 10, 5, 5, 6, 6, 4, 4, 5], simple=False),
    'two holes, own bridges': _polygon(*_keyholed(_outline, [_square_hole, _round_hole], [0, 1]), simple=False),
    'two holes, one bridge point': _polygon(*_keyholed(_outline, [_square_hole, _round_hole], [0, 0]), simple=False),
    'six holes, one bridge point': _polygon(*_keyholed(_ring((0, 0), (10, 0), (10, 10), (0, 10)),
                                                       [_square(6*np.cos(a), 6*np.sin(a), 0.4, cw=True)
                                                        for a in np.linspace(0.15, np.pi/2 - 0.15, 6)], [0]*6),
                                            simple=False),
    'island in a hole': _polygon(*_keyholed(_ring((0, 0), (10, 0), (10, 10), (0, 10)),
                                            [_keyholed(_square(5, 5, 3, cw=True), [_square(5, 5, 1)], [0])], [0]),
                                 simple=False),
    'ground plane, 200 holes': _polygon(*_ground_plane(20, 10), simple=False),
    # the inner hole sees no outline point, only those of the C around it (a bar blocks its opening)
    'hole behind holes': _polygon(*_keyholed(_ring((0, 0), (20, 0), (20, 20), (0, 20)),
                                             [_square(10, 10, 0.5, cw=True),
                                              _ring((6, 6), (6, 14), (13, 14), (13, 13), (7, 13), (7, 7), (13, 7), (13, 6)),
                                              _ring((14, 4), (14, 16), (15, 16), (15, 4))], [0, 1, 2]),
                                  simple=False),
    'pinched': _polygon(*_ring((0, 0), (1, 0), (1, 1), (2, 1), (2, 2), (1, 2), (1, 1), (0, 1)), simple=False),
    'hole touching the outline': _polygon(*_ring((0, 0), (2, 0), (1, 1), (3, 1), (2, 0), (4, 0), (4, 4), (0, 4)),
                                          simple=False),
    'notch touching the far side': _polygon(*_ring((0, 0), (4, 0), (4, 4), (3, 4), (2, 0), (1, 4), (0, 4)), simple=False),
    'spike': _polygon(*_ring((0, 0), (1, 0), (1, 0.5), (2, 0.5), (1, 0.5), (1, 1), (0, 1)), simple=False),
    'spike inwards': _polygon(*_ring((0, 0), (2, 0), (2, 2), (1, 2), (1, 1), (1, 2), (0, 2)), simple=False),
    'edges along each other': _polygon(*_ring((0, 0), (4, 0), (4, 2), (1, 2), (3, 2), (3, 4), (1, 4), (1, 2), (0, 2)),
                                       simple=False),
    'square twice': _polygon(*_ring((0, 0), (1, 0), (1, 1), (0, 1), (0, 0), (1, 0), (1, 1), (0, 1)), simple=False),
    'square and back': _polygon(*_ring((0, 0), (1, 0), (1, 1), (0, 1), (0, 0), (0, 1), (1, 1), (1, 0)), simple=False),
    'line there and back': _polygon(*_ring((0, 0), (1, 1), (2, 2), (1, 1)), simple=False),
    # crossing edges
    'bowtie': _polygon(*_ring((0, 0), (1, 1), (1, 0), (0, 1)), simple=False),
    'pentagram': _polygon(*_star_polygon(5, 2), simple=False),
    'star 7/2': _polygon(*_star_polygon(7, 2), simple=False),
    'star 7/3': _polygon(*_star_polygon(7, 3), simple=False),
    'bridge through a hole': _polygon(*_keyholed(_outline, [_square_hole, _round_hole], [0, 0], nearest=False),
                                      simple=False),
    'coil, two turns': _polygon((1 + 0.1*_coil_t/(4*np.pi))*np.cos(_coil_t), (1 + 0.1*_coil_t/(4*np.pi))*np.sin(_coil_t),
                                simple=False),
    'random, 12 points': _polygon(*_random(12, 1), simple=False),
    'random, 40 points': _polygon(*_random(40, 2), simple=False),
}


def fuzzed(count, seed=0):
    """count random polygons of each kind, the kinds that find rounding trouble: random points (edges
    crossing everywhere), points on a small integer grid (points on other edges, repeated points,
    edges along each other), the same with noise of 1e-13 (nearly so), holes anywhere joined to an
    outline (bridges across holes and each other) and polygons up to 1e8 times their size away from
    the origin (further out the coordinates keep too few digits of the shape, also for IsInside())"""
    rng = np.random.RandomState(seed)
    polys = {}
    for i in range(count):
        polys['random %d' % i] = _polygon(*rng.uniform(0, 1, (2, rng.randint(3, 40))), simple=False)
    for i in range(count):
        polys['grid %d' % i] = _polygon(*rng.randint(0, rng.randint(2, 6), (2, rng.randint(3, 30))), simple=False)
    for i in range(count):
        n = rng.randint(3, 20)
        polys['grid, noise %d' % i] = _polygon(*(rng.randint(0, 4, (2, n)) + rng.uniform(-1e-13, 1e-13, (2, n))), simple=False)
    for i in range(count):
        holes = [_circle(rng.randint(3, 12), rng.uniform(0.1, 0.8), tuple(rng.uniform(1, 9, 2)), cw=True)
                 for _ in range(rng.randint(1, 8))]
        polys['holes %d' % i] = _polygon(*_keyholed(_outline, holes, rng.randint(0, 4, len(holes))), simple=False)
    for i in range(count):
        p = (rng.uniform(0, 1, (2, rng.randint(3, 30))) + 10.0**rng.randint(0, 9))*10.0**rng.randint(-6, 7)
        polys['far out %d' % i] = _polygon(*p, simple=False)
    return polys


def winding(x, y, pts):
    """the winding number of the closed polygon x, y at each point, counted along a ray towards +x
    (an edge counts from its lower end, inclusive, to its upper end, exclusive)"""
    w = np.zeros(len(pts), int)
    px, py = pts[:, 0], pts[:, 1]
    for i in range(len(x)):
        x0, y0, x1, y1 = x[i - 1], y[i - 1], x[i], y[i]
        up, down = (y0 <= py) & (y1 > py), (y1 <= py) & (y0 > py)
        if not (up.any() or down.any()):
            continue
        with np.errstate(divide='ignore', invalid='ignore'):
            right = (x0 - px) + (py - y0)*(x1 - x0)/(y1 - y0) > 0   # differences: no digits lost far out
        w += (up & right).astype(int) - (down & right).astype(int)
    return w


def _contained(tri, pts, eps=1e-12):
    """for each point, the number of triangles that hold it (inside by more than eps)"""
    cnt = np.zeros(len(pts), int)
    P = pts[None]
    for i in range(0, len(tri), 200):
        A, B, C = (tri[i:i + 200, k, None] for k in range(3))
        def o(p, q, r):
            return (q[..., 0] - p[..., 0])*(r[..., 1] - p[..., 1]) - (q[..., 1] - p[..., 1])*(r[..., 0] - p[..., 0])
        area = o(A, B, C)
        s, e = np.sign(area), eps*np.abs(area)
        cnt += ((o(B, C, P)*s > e) & (o(C, A, P)*s > e) & (o(A, B, P)*s > e) & (area != 0)).sum(0)
    return cnt


def _near_outline(x, y, pts, d):
    near = np.zeros(len(pts), bool)
    for i in range(len(x)):
        p = np.array([x[i - 1], y[i - 1]])
        v = np.array([x[i], y[i]]) - p
        L2 = v @ v
        t = np.clip(((pts - p) @ v)/L2, 0, 1) if L2 > 0 else np.zeros(len(pts))
        near |= np.linalg.norm(pts - p - t[:, None]*v, axis=1) <= d
    return near


def check_polygon(x, y, simple=False, n_points=20000, seed=0, solids=True):
    """triangulate the polygon x, y (plane z=0) and compare it with IsInside(), and IsInside() with
    winding(); with solids also as a linear and a rotational polygon (check_linpoly(), check_rotpoly());
    returns a dict, its 'problems' list is empty if all is right"""
    x, y = np.asarray(x, float), np.asarray(y, float)
    poly = ContinuousStructure().AddMetal('m').AddPolygon([list(x), list(y)], 'z', 0)
    t0 = time.perf_counter()
    res = poly.GetTriangles(1e-3)
    dt = time.perf_counter() - t0
    tri = res[0][res[1].astype(int)][:, :, :2] if res is not None else np.zeros((0, 3, 2))
    area = 0.5*((tri[:, 1, 0] - tri[:, 0, 0])*(tri[:, 2, 1] - tri[:, 0, 1])
                - (tri[:, 1, 1] - tri[:, 0, 1])*(tri[:, 2, 0] - tri[:, 0, 0]))
    lo, hi = np.array([x.min(), y.min()]), np.array([x.max(), y.max()])
    size = max(hi - lo)
    # the tolerance of PolygonRegion(), more far out, where the coordinates are rounded coarser
    tol = max(1e-12*size, 64*np.finfo(float).eps*max(abs(x).max(), abs(y).max()))
    on = max(1e-9*size, tol)   # on the outline (or as close as that) both answers are right
    pts = np.random.RandomState(seed).uniform(lo - 0.05*(hi - lo), hi + 0.05*(hi - lo), size=(n_points, 2))
    pts = pts[~_near_outline(x, y, pts, on)]
    is_inside = lambda q: np.array([poly.IsInside([p[0], p[1], 0]) for p in q], bool)
    inside = is_inside(pts)
    cnt = _contained(tri, pts)
    r = dict(x=x, y=y, tri=tri, dt=dt, gaps=pts[inside & (cnt == 0)], overlaps=pts[inside & (cnt > 1)],
             outside=pts[~inside & (cnt > 0)], problems=[], notes=[])
    for key in ('gaps', 'overlaps', 'outside'):
        if len(r[key]):
            r['problems'].append('%d of %d points: %s' % (len(r[key]), len(pts), key))
    # IsInside() itself: against the winding number at the random points, and next to the vertices,
    # where the ray of the winding number passes through them (at most 500 of them)
    wrong = pts[inside != (winding(x, y, pts) != 0)]
    step = max(1, len(x)//500)
    probes = []
    for i in range(0, len(x), step):
        d = min(np.hypot(x[i] - x[i - 1], y[i] - y[i - 1]), np.hypot(x[(i + 1) % len(x)] - x[i], y[(i + 1) % len(x)] - y[i]))
        if d > 0:
            probes += [(x[i] + s*1e-3*d, y[i]) for s in (-1, 1)] + [(x[i], y[i] + s*1e-3*d) for s in (-1, 1)]
    probes = np.array(probes).reshape(-1, 2)
    probes = probes[~_near_outline(x, y, probes, on)]
    wrong = np.r_[wrong, probes[is_inside(probes) != (winding(x, y, probes) != 0)]]
    r['wrong_inside'] = wrong
    if len(wrong):
        r['problems'].append('IsInside() against the winding number: %d points wrong' % len(wrong))
    off = int((~is_inside(np.c_[x[::step], y[::step]])).sum())
    if off:
        r['problems'].append('IsInside() false at %d vertices' % off)
    # a point closer than tol to the line of its neighbours may become a flat triangle, either way round
    flat = tol*size
    if (area < -flat).any():
        r['problems'].append('turned against the normal: %d triangles' % (area < -flat).sum())
    n = sum(1 for i in range(len(x)) if (x[i], y[i]) != (x[i - 1], y[i - 1]))
    if simple:
        xr, yr = x - x[0], y - y[0]   # relative to a vertex, not to lose the digits far out
        shoelace = 0.5*abs(xr @ np.roll(yr, -1) - yr @ np.roll(xr, -1))
        if abs(abs(area).sum() - shoelace) > 1e-9*shoelace:
            r['problems'].append('area %.9g, not %.9g' % (abs(area).sum(), shoelace))
        if len(tri) != n - 2:
            r['notes'].append('%d triangles for %d points' % (len(tri), n))
    r['n'] = n
    if solids and (poly.GetDimension() == 1):
        r['problems'] += check_line(x, y)
    elif solids:
        r['problems'] += check_linpoly(x, y, area.sum())
        r['problems'] += check_rotpoly(x, y, tri)
    return r


def _closed_volume(res):
    """for the triangles res of GetTriangles(): the number of edges that are not closed (used as
    often in one direction as in the other, by position, so that coincident walls pair up) and the
    enclosed volume"""
    verts, tris = res
    tris = tris.astype(int)
    _, ids = np.unique(verts, axis=0, return_inverse=True)
    t = ids.reshape(-1)[tris]
    e = np.r_[t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]
    e = e[e[:, 0] != e[:, 1]]
    key = np.minimum(e[:, 0], e[:, 1])*len(verts) + np.maximum(e[:, 0], e[:, 1])
    net = np.bincount(np.unique(key, return_inverse=True)[1].reshape(-1), weights=np.where(e[:, 0] < e[:, 1], 1, -1))
    rel = verts - verts[0]   # relative to a vertex, not to lose the digits far out
    a, b, c = (rel[tris[:, k]] for k in range(3))
    return int((net != 0).sum()), np.einsum('ij,ij->i', a, np.cross(b, c)).sum()/6


def check_linpoly(x, y, area):
    """extrude the polygon x, y by 1: a closed surface with the volume area; returns the problems"""
    res = ContinuousStructure().AddMetal('m').AddLinPoly([list(x), list(y)], 'z', 0, 1).GetTriangles(1e-3)
    if res is None:
        return [] if area == 0 else ['linear polygon: no triangles']
    open_edges, vol = _closed_volume(res)
    problems = ['linear polygon: %d edges not closed' % open_edges] if open_edges else []
    if abs(vol - area) > 1e-9*max(area, 1e-300):
        problems.append('linear polygon: volume %.9g, not %.9g' % (vol, area))
    return problems


def check_line(x, y):
    """the polygon x, y with its points on a line, extruded by 1 and turned by 90 degree as in
    check_rotpoly(): sheets of the segment between the two points furthest apart, with its area (a little
    less for the flat facets of the turned one); returns the problems"""
    d = np.hypot(x[:, None] - x[None, :], y[:, None] - y[None, :])
    i, j = np.unravel_index(d.argmax(), d.shape)
    size = max(np.ptp(x), np.ptp(y))
    shift = size - y.min()
    m = ContinuousStructure().AddMetal('m')
    problems = []
    for what, prim, expect in (('linear polygon', m.AddLinPoly([list(x), list(y)], 'z', 0, 1), d[i, j]),
                               ('rotational polygon', m.AddRotPoly([list(y + shift), list(x)], 'x', 0, 'z', [0, np.pi/2]),
                                np.pi/2*d[i, j]*((y[i] + y[j])/2 + shift))):
        res = prim.GetTriangles(1e-3*size)
        if res is None:
            problems.append('%s: no triangles' % what)
            continue
        a, b, c = (res[0][res[1][:, k]] for k in range(3))
        sheet = np.linalg.norm(np.cross(b - a, c - a), axis=1).sum()/2
        if not (expect*(1 - 1e-2) < sheet < expect*(1 + 1e-9)):
            problems.append('%s: area %.6g, not %.6g' % (what, sheet, expect))
    return problems


def check_rotpoly(x, y, tri):
    """turn the polygon x, y (y shifted to start one size away from the axis) about x, by 90 degree and
    by a full turn, where the wall of a hole is a closed surface of its own: closed surfaces with the
    volume of Pappus, the angle times the integral of the radius over the area of the triangles tri, a
    little less for their flat facets; returns the problems"""
    size = max(np.ptp(x), np.ptp(y))
    shift = size - y.min()
    r = list(y + shift)
    a2 = (tri[:, 1, 0] - tri[:, 0, 0])*(tri[:, 2, 1] - tri[:, 0, 1]) - (tri[:, 1, 1] - tri[:, 0, 1])*(tri[:, 2, 0] - tri[:, 0, 0])
    moment = np.sum(0.5*np.abs(a2)*(tri[:, :, 1].mean(1) + shift))
    problems = []
    for turn, angle in (('quarter', np.pi/2), ('full', 2*np.pi)):
        # normal x: the rows are y (the radius, at angle 0) and z (along the axis z)
        res = ContinuousStructure().AddMetal('m').AddRotPoly([r, list(x)], 'x', 0, 'z', [0, angle]).GetTriangles(1e-3*size)
        expect = angle*moment
        what = 'rotational polygon, %s turn' % turn
        if res is None:
            if expect != 0:
                problems.append(what + ': no triangles')
            continue
        open_edges, vol = _closed_volume(res)
        if open_edges:
            problems.append('%s: %d edges not closed' % (what, open_edges))
        if not (expect*(1 - 1e-2) < vol < expect*(1 + 1e-9)):
            problems.append('%s: volume %.6g, not %.6g' % (what, vol, expect))
    return problems


def _xml_polygons(fn):
    csx = ContinuousStructure()
    err = csx.ReadFromXML(fn)
    if err:
        sys.exit('%s: %s' % (fn, err))
    polys = {}
    for prop in csx.GetAllProperties():
        for prim in prop.GetAllPrimitives():
            if isinstance(prim, CSPrimPolygon):
                x, y = prim.GetCoords()
                name = '%s %s %d' % (prop.GetName(), prim.GetTypeName(), prim.GetID())
                polys[name] = _polygon(x, y, simple=False)
    return polys


def plot(name, r, ax):
    from matplotlib.collections import PolyCollection
    rng = np.random.RandomState(0)
    if len(r['tri']):
        ax.add_collection(PolyCollection(r['tri'], facecolors=rng.uniform(0.55, 0.95, (len(r['tri']), 3)),
                                         edgecolors='0.25', linewidths=0.3))
    ax.plot(np.r_[r['x'], r['x'][:1]], np.r_[r['y'], r['y'][:1]], 'k-', lw=1)
    for key, c in (('gaps', 'red'), ('overlaps', 'orange'), ('outside', 'blue'), ('wrong_inside', 'magenta')):
        if len(r[key]):
            ax.plot(r[key][:, 0], r[key][:, 1], '.', color=c, ms=2, label=key)
    ax.autoscale_view()
    w, h = np.ptp(r['x']), np.ptp(r['y'])
    if 0.02 < h/max(w, 1e-300) < 50:
        ax.set_aspect('equal')
    status = '\n'.join(r['problems']) or 'ok'
    ax.set_title('%s: %d points, %d triangles, %.2f ms\n%s' % (name, r['n'], len(r['tri']), 1e3*r['dt'], status),
                 fontsize=7, color='red' if r['problems'] else 'black')
    ax.tick_params(labelsize=5)
    if any(len(r[k]) for k in ('gaps', 'overlaps', 'outside', 'wrong_inside')):
        ax.legend(fontsize=5, loc='upper right')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('names', nargs='*', help='only these polygons (default: all)')
    ap.add_argument('--xml', help='check the polygons of this structure instead')
    ap.add_argument('--png', metavar='DIR', help='write DIR/gallery.png and a PNG per polygon')
    ap.add_argument('--fuzz', type=int, metavar='N', help='N polygons of each kind of fuzzed() instead')
    ap.add_argument('--seed', type=int, default=0, help='the seed for --fuzz (default 0)')
    ap.add_argument('--points', type=int, help='random points per polygon (default 20000, 2000 with --fuzz)')
    args = ap.parse_args(argv)
    points = args.points or (2000 if args.fuzz else 20000)
    polys = _xml_polygons(args.xml) if args.xml else fuzzed(args.fuzz, args.seed) if args.fuzz else POLYGONS
    if args.names:
        missing = [n for n in args.names if n not in polys]
        if missing:
            sys.exit('unknown: %s (known: %s)' % (', '.join(missing), ', '.join(polys)))
        polys = {n: polys[n] for n in args.names}
    results = {n: check_polygon(p['x'], p['y'], p['simple'], points) for n, p in polys.items()}
    failed = 0
    w = max(len(n) for n in results)
    for n, r in results.items():
        known = polys[n]['known']
        if r['problems'] and not known:
            failed += 1
        if args.fuzz and not r['problems']:
            continue
        status = '; '.join(r['problems']) or 'ok'
        if known:
            status += '  [known: %s]' % known if r['problems'] else '  [marked known, but passes]'
        notes = ('  (%s)' % ', '.join(r['notes'])) if r['notes'] else ''
        print('%-*s %6d pts %6d tris %8.2f ms  %s%s' % (w, n, r['n'], len(r['tri']), 1e3*r['dt'], status, notes))
    if args.fuzz:
        print('%d of %d polygons fail' % (failed, len(results)))
        results = {n: r for n, r in results.items() if r['problems']}   # PNGs of those only
    if args.png and results:
        import matplotlib
        matplotlib.use('Agg')
        import matplotlib.pyplot as plt
        os.makedirs(args.png, exist_ok=True)
        cols = min(4, len(results))
        rows = math.ceil(len(results)/cols)
        fig, axs = plt.subplots(rows, cols, figsize=(4*cols, 3.6*rows), squeeze=False)
        for ax in axs.flat[len(results):]:
            ax.axis('off')
        for ax, (n, r) in zip(axs.flat, results.items()):
            plot(n, r, ax)
            f1, a1 = plt.subplots(figsize=(7, 6))
            plot(n, r, a1)
            f1.tight_layout()
            f1.savefig(os.path.join(args.png, ''.join(c if c.isalnum() else '_' for c in n) + '.png'), dpi=150)
            plt.close(f1)
        fig.tight_layout()
        fig.savefig(os.path.join(args.png, 'gallery.png'), dpi=110)
        print('wrote', os.path.join(args.png, 'gallery.png'))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
