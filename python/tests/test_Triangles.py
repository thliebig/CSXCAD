"""Tests for CSPrimitives.GetTriangles, GetLines and GetPoints.

A solid gives closed surfaces oriented outwards, its vertices on the true
surface and within the tolerance of it; a 2D primitive an open surface; what
has no surface comes as lines or points.
"""
import math
import unittest
from collections import Counter

import numpy as np

from CSXCAD import ContinuousStructure
from CSXCAD.CSRectGrid import CoordinateSystem

from polygon_triangles import POLYGONS, check_polygon, fuzzed

TOL = 1e-3


def volume(verts, tris):
    a, b, c = (verts[tris[:, i]] for i in range(3))
    return np.einsum('ij,ij->i', a, np.cross(b, c)).sum()/6


def unpaired_edges(tris):
    """directed edges that are not met exactly once in the opposite direction"""
    cnt = Counter(map(tuple, np.r_[tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]].tolist()))
    return sum(1 for (p, q), k in cnt.items() if k != 1 or cnt.get((q, p), 0) != 1)


class Test_Triangles(unittest.TestCase):
    def setUp(self):
        self.csx = ContinuousStructure()
        self.m = self.csx.AddMetal('metal')

    def assertSolid(self, prim, vol):
        verts, tris = prim.GetTriangles(TOL)
        self.assertEqual(unpaired_edges(tris), 0, 'not closed or not consistently oriented')
        # inscribed facets: a little less volume, never more
        self.assertLessEqual(volume(verts, tris), vol*(1 + 1e-12))
        self.assertGreater(volume(verts, tris), vol*(1 - 1e-2))
        for p in verts:
            self.assertTrue(prim.IsInside(list(p), 1e-9), 'vertex off the surface')

    def test_solids(self):
        m = self.m
        self.assertSolid(m.AddBox([0, 0, 0], [1, 2, 3]), 6)
        cb = m.AddBox([1, 0, 0], [2, math.pi/2, 1])
        cb.SetCoordinateSystem(CoordinateSystem.CYLINDRICAL)
        self.assertSolid(cb, 3/2*math.pi/2)
        mb = m.AddMultiBox()
        mb.AddBox([0, 0, 0], [1, 1, 1])
        mb.AddBox([0.5, 0, 0], [2, 1, 1])        # overlapping parts, each closed
        self.assertSolid(mb, 2.5)
        mb.AddBox([3, 0, 0.5], [4, 1, 0.5])      # flat: in a solid a closed box of next to no thickness
        self.assertEqual(unpaired_edges(mb.GetTriangles(TOL)[1]), 0)
        self.assertSolid(m.AddSphere([1, 2, 3], 2), 4/3*math.pi*8)
        self.assertSolid(m.AddSphericalShell([0, 0, 0], 2, 0.5), 4/3*math.pi*(2.25**3 - 1.75**3))
        # thinner than the tolerance: both spheres with the same segments, so that they do not cross
        verts, tris = m.AddSphericalShell([0, 0, 0], 1, 0.01).GetTriangles(0.011)
        outer = np.linalg.norm(verts, axis=1) > 1
        self.assertEqual(outer.sum(), (~outer).sum())
        self.assertSolid(m.AddCylinder([0, 0, 0], [1, 1, 1], 0.5), math.pi*0.25*math.sqrt(3))
        self.assertSolid(m.AddCylindricalShell([0, 0, 0], [0, 0, 2], 1, 0.2), math.pi*(1.1**2 - 0.9**2)*2)
        self.assertSolid(m.AddLinPoly([[0, 2, 2, 1, 0], [0, 0, 2, 1, 2]], 'z', 0.5, 1.5), 4.5)
        self.assertSolid(m.AddRotPoly([[1, 2, 2, 1], [0, 0, 1, 1]], 'x', 0, 'z', [0, math.pi/2]), 3*math.pi/4)
        # normal y: the rows are z and x, the profile x 0..1, z 0..2 turned about z: a cylinder
        self.assertSolid(m.AddRotPoly([[0, 2, 2, 0], [0, 0, 1, 1]], 'y', 0, 'z', [0, 2*math.pi]), 2*math.pi)
        # across the axis, x -1..2, z 0..1: x < 0 lies on the other side, so a quarter turn gives a quarter
        # of radius 2 and opposite it a quarter of radius 1
        self.assertSolid(m.AddRotPoly([[0, 0, 1, 1], [-1, 2, 2, -1]], 'y', 0, 'z', [0, math.pi/2]), 5*math.pi/4)
        tetra = ([0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1])
        inside_out = ([0, 1, 2], [0, 3, 1], [0, 2, 3], [1, 3, 2])
        ph = m.AddPolyhedron()
        for p in tetra:
            ph.AddVertex(*p)
        for f in inside_out:
            ph.AddFace(f)
        self.assertSolid(ph, 1/6)
        ph = m.AddPolyhedron()                     # every face with points of its own, as in an STL file
        for k, f in enumerate(inside_out):
            for i in f:
                ph.AddVertex(*tetra[i])
            ph.AddFace([3*k, 3*k + 1, 3*k + 2])
        self.assertSolid(ph, 1/6)
        ph = m.AddPolyhedron()                     # a hollow cube, the wall of the cavity facing it
        for lo, hi, inward in ((0, 3, False), (1, 2, True)):
            n = ph.GetNumVertices()
            for z in (lo, hi):
                for y in (lo, hi):
                    for x in (lo, hi):
                        ph.AddVertex(x, y, z)
            for f in ([0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]):
                ph.AddFace([n + i for i in (f[::-1] if inward else f)])
        self.assertSolid(ph, 26)
        ph = m.AddPolyhedron()                     # a block of 2x2x2 cubes, every second one inside out: both
        for x0, y0, z0 in np.ndindex(2, 2, 2):     # copies of the walls between them face the same way
            n = ph.GetNumVertices()
            for z, y, x in np.ndindex(2, 2, 2):
                ph.AddVertex(x0 + x, y0 + y, z0 + z)
            for f in ([0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]):
                ph.AddFace([n + i for i in (f[::-1] if (x0 + y0 + z0) % 2 else f)])
        self.assertSolid(ph, 8)
        verts, tris = m.AddWire([[0, 1, 1], [0, 0, 1], [0, 0, 0]], 0.1).GetTriangles(TOL)
        self.assertEqual(unpaired_edges(tris), 0)  # a union of closed parts

    def test_sheets(self):
        # a square with a hole joined to its outline at (0, 5)-(4, 5): the bridge's points come twice
        keyhole = [[0, 0, 10, 10, 0, 0, 4, 4, 6, 6, 4, 4], [5, 0, 0, 10, 10, 5, 5, 6, 6, 4, 4, 5]]
        for prim, area, normal in ((self.m.AddBox([0, 0, 1], [1, 2, 1]), 2, [0, 0, 1]),
                                   (self.m.AddPolygon([[0, 1, 1, 0.5, 0], [0, 0, 1, 0.5, 1]], 'x', 0.5), 0.75, [1, 0, 0]),
                                   (self.m.AddPolygon(keyhole, 'z', 0), 96, [0, 0, 1]),
                                   # no angle: the profile, turned about x to the start angle
                                   (self.m.AddRotPoly([[1, 2, 2, 1], [0, 0, 1, 1]], 'z', 0, 'x', [0.3, 0.3]), 1,
                                    [0, -math.sin(0.3), math.cos(0.3)])):
            verts, tris = prim.GetTriangles(TOL)
            a, b, c = (verts[tris[:, i]] for i in range(3))
            n = np.cross(b - a, c - a)
            self.assertAlmostEqual(np.linalg.norm(n, axis=1).sum()/2, area)
            self.assertTrue(np.all(n @ np.array(normal) > 0))
        # by their area (a little less for the flat facets of a curved one): a shell without a width is its
        # wall once; points on one line give their segment, extruded a wall, turned two cones (across the
        # axis; normal y, rows z and x), or a disc once if the line is square to the axis
        for prim, area in ((self.m.AddCylindricalShell([0, 0, 0], [0, 0, 3], 1, 0), 6*math.pi),
                           (self.m.AddSphericalShell([0, 0, 0], 1, 0), 4*math.pi),
                           (self.m.AddLinPoly([[0, 3, 1], [0, 3, 1]], 'z', 0, 2), 6*math.sqrt(2)),
                           (self.m.AddRotPoly([[0, 1], [-1, 2]], 'y', 0, 'z', [0, 2*math.pi]), 5*math.pi*math.sqrt(10)/3),
                           (self.m.AddRotPoly([[0.4, 0.4], [-1, 2]], 'y', 0, 'z', [0, 2*math.pi]), 4*math.pi)):
            verts, tris = prim.GetTriangles(TOL)
            a, b, c = (verts[tris[:, i]] for i in range(3))
            sheet = np.linalg.norm(np.cross(b - a, c - a), axis=1).sum()/2
            self.assertLessEqual(sheet, area)
            self.assertGreater(sheet, area*(1 - 1e-2))
        # flat boxes of a multi box that overlap: the union once, 28 and not 32; in cylindrical coordinates
        # a box a turn further lies within the first one
        cyl = ContinuousStructure()
        cyl.SetMeshType(CoordinateSystem.CYLINDRICAL)
        for m, boxes, area in ((self.m, (([-3, -3, 0], [1, 1, 0]), ([-1, -1, 0], [3, 3, 0])), 28),
                               (cyl.AddMetal('m'), (([1, -0.5, 0], [2, 0.5, 0]), ([1, 6, 0], [2, 6.5, 0])), 1.5)):
            mb = m.AddMultiBox()
            for box in boxes:
                mb.AddBox(*box)
            verts, tris = mb.GetTriangles(TOL)
            a, b, c = (verts[tris[:, i]] for i in range(3))
            self.assertAlmostEqual(np.linalg.norm(np.cross(b - a, c - a), axis=1).sum()/2, area, delta=1e-2*area)

    def test_transform(self):
        box = self.m.AddBox([0, 0, 0], [1, 2, 3])
        box.GetTransform().AddTransform('Scale', [-1, 2, 1])      # a reflection
        box.GetTransform().AddTransform('RotateAxis', 'z', 30)
        verts, tris = box.GetTriangles(TOL)
        self.assertEqual(unpaired_edges(tris), 0)
        self.assertAlmostEqual(volume(verts, tris), 12)          # still outwards
        for p in verts:
            self.assertTrue(box.IsInside(list(p), 1e-9))
        # never updated, in a structure with cylindrical coordinates: the centre is r 1, alpha 90 degrees
        csx = ContinuousStructure()
        csx.SetMeshType(CoordinateSystem.CYLINDRICAL)
        verts, tris = csx.AddMetal('m').AddSphere([1, math.pi/2, 0], 0.5).GetTriangles(TOL)
        np.testing.assert_allclose(verts.mean(0), [0, 1, 0], atol=1e-9)

    def test_lines_and_points(self):
        m, CYL = self.m, CoordinateSystem.CYLINDRICAL
        def polar(start, stop):
            box = m.AddBox(start, stop)
            box.SetCoordinateSystem(CYL)
            return box
        def length(prim):
            verts, segments = prim.GetLines(TOL)
            return np.linalg.norm(verts[segments[:, 1]] - verts[segments[:, 0]], axis=1).sum()

        # lines by their length; an arc a little shorter for its chords
        for prim, expect in ((m.AddBox([1, 2, 0], [1, 2, 3]), 3),
                             (polar([1, 0.5, 2], [3, 0.5, 2]), 2),
                             (polar([2, 0, 1], [2, math.pi/2, 1]), math.pi),
                             (polar([1, 0, 0], [1, 7, 0]), 2*math.pi),
                             (m.AddCylinder([0, 0, 0], [0, 3, 4], 0), 5),
                             (m.AddCylindricalShell([0, 0, 0], [0, 0, 2], 0, 0), 2),
                             (m.AddCurve([[0, 3, 3, 3], [0, 0, 0, 4], [0, 0, 0, 0]]), 7),
                             (m.AddWire([[0, 1], [0, 0], [0, 0]], 0), 1),
                             (m.AddPolygon([[0, 3, 1], [0, 4, 4/3]], 'z', 0), 5),
                             (m.AddLinPoly([[1, 1, 1], [2, 2, 2]], 'x', 0, -2), 2),
                             (m.AddRotPoly([[1, 1, 1], [2, 2, 2]], 'y', 0, 'z', [0, math.pi]), 2*math.pi),
                             (m.AddRotPoly([[0, 1], [1, 3]], 'y', 0, 'z', [1, 1]), math.sqrt(5)),
                             (m.AddRotPoly([[0, 1], [0, 0]], 'y', 0, 'z', [0, 1]), 1)):
            self.assertLessEqual(length(prim), expect*(1 + 1e-12), prim)
            self.assertGreater(length(prim), expect*(1 - 1e-2), prim)
            self.assertIsNone(prim.GetTriangles(TOL), prim)
            self.assertIsNone(prim.GetPoints(), prim)

        for prim in (m.AddPoint([1, 2, 3]), m.AddBox([1, 2, 3], [1, 2, 3]), m.AddCurve([[1, 1], [2, 2], [3, 3]]),
                     m.AddCylinder([1, 2, 3], [1, 2, 3], 0), m.AddSphere([1, 2, 3], 0),
                     m.AddSphericalShell([1, 2, 3], 0, 0), m.AddPolygon([[2, 2], [3, 3]], 'x', 1),
                     m.AddRotPoly([[3, 3], [math.sqrt(5), math.sqrt(5)]], 'y', 0, 'z', [math.atan2(2, 1)]*2)):
            np.testing.assert_allclose(prim.GetPoints(), [[1, 2, 3]], atol=1e-12, err_msg=str(prim))
            self.assertIsNone(prim.GetLines(TOL), prim)
            self.assertIsNone(prim.GetTriangles(TOL), prim)

        # a multi box gives every box as what it is
        mb = m.AddMultiBox()
        mb.AddBox([0, 0, 0], [1, 1, 1])
        mb.AddBox([2, 0, 0], [2, 0, 5])
        mb.AddBox([3, 3, 3], [3, 3, 3])
        self.assertEqual(len(mb.GetTriangles(TOL)[1]), 12)
        self.assertEqual(mb.GetTriangles(TOL)[0].max(), 1)       # no vertex of the other boxes
        self.assertAlmostEqual(length(mb), 5)
        np.testing.assert_allclose(mb.GetPoints(), [[3, 3, 3]])

        # a surface or a solid has neither, also not the axis of a wire with a radius
        for prim in (m.AddBox([0, 0, 0], [1, 1, 0]), m.AddWire([[0, 1], [0, 0], [0, 0]], 0.1)):
            self.assertIsNone(prim.GetLines(TOL))
            self.assertIsNone(prim.GetPoints())

        # the arc within the tolerance of the transformed circle, here 10 times larger
        arc = polar([1, 0, 0], [1, math.pi, 0])
        arc.GetTransform().AddTransform('Scale', [10, 10, 10])
        verts, segments = arc.GetLines(TOL)
        mid = verts[segments].mean(axis=1)
        self.assertGreaterEqual(np.linalg.norm(mid, axis=1).min(), 10 - TOL)
        np.testing.assert_allclose(verts[[0, -1]], [[10, 0, 0], [-10, 0, 0]], atol=1e-12)

    def test_nested(self):
        # a body smaller than another one around the same axis, by less than the tolerance, stays inside of
        # its triangles
        m, CYL, tol = self.m, CoordinateSystem.CYLINDRICAL, 0.02
        def polar(r, h):
            box = m.AddBox([0, 0.3, -h], [r, 0.3 + 2*math.pi, h])
            box.SetCoordinateSystem(CYL)
            return box
        shapes = [lambda r, h: m.AddCylinder([0, 0, -h], [0, 0, h], r),
                  lambda r, h: m.AddCylinder([0, 0, h], [0, 0, -h], r),
                  polar,
                  lambda r, h: m.AddRotPoly([[-h, h, h, -h], [0, 0, r, r]], 'y', 0, 'z', [0.2, 0.2 + 2*math.pi])]
        pairs = [(a, b) for a in shapes for b in shapes]
        pairs.append((lambda r, h: m.AddSphere([0, 0, 0], r), )*2)
        for r in np.linspace(1, 3, 21):
            for outer, inner in pairs:
                v, t = outer(r, 1).GetTriangles(tol)
                w = inner(r - tol/10, 0.9).GetTriangles(tol)[0]
                n = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
                # behind the planes of all triangles, the outer body is convex
                self.assertLess((n @ w.T - (n*v[t[:, 0]]).sum(1)[:, None]).max(), 0)

    def test_tolerance(self):
        # a tolerance out of reach: 4096 segments with two vertices each, and the centres of the caps
        self.assertEqual(len(self.m.AddCylinder([0, 0, 0], [0, 0, 1], 1).GetTriangles(1e-12)[0]), 2*4096 + 2)
        for tol in (1e-1, 1e-3):
            verts, tris = self.m.AddSphere([0, 0, 0], 1).GetTriangles(tol)
            # the midpoints of the facets and of their edges stay within tol of the sphere
            a, b, c = (verts[tris[:, i]] for i in range(3))
            for p in ((a + b + c)/3, (a + b)/2):
                self.assertGreaterEqual(np.linalg.norm(p, axis=1).min(), 1 - tol)
        # an elliptic cylinder (x stretched 10 times): its wall within the tolerance too, by the
        # distance of the chord midpoints from F = (x/10)^2 + y^2 - 1 = 0, to first order |F|/|grad F|
        cyl = self.m.AddCylinder([0, 0, 0], [0, 0, 1], 1)
        cyl.GetTransform().AddTransform('Scale', [10, 1, 1])
        verts, tris = cyl.GetTriangles(TOL)
        F = lambda p: (p[:, 0]/10)**2 + p[:, 1]**2 - 1
        E = np.r_[tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]
        wall = (np.abs(F(verts[E[:, 0]])) < 1e-9) & (np.abs(F(verts[E[:, 1]])) < 1e-9)
        mid = (verts[E[wall, 0]] + verts[E[wall, 1]])/2
        self.assertLessEqual((np.abs(F(mid))/np.hypot(mid[:, 0]/50, 2*mid[:, 1])).max(), TOL)

    def test_odd_polygons(self):
        # the polygons of polygon_triangles.py against IsInside(); one marked known must still fail
        for name, p in POLYGONS.items():
            with self.subTest(name):
                problems = check_polygon(p['x'], p['y'], p['simple'], n_points=2000)['problems']
                if p['known']:
                    if problems:
                        self.skipTest('known: ' + p['known'])
                    self.fail('passes now: drop its known mark in polygon_triangles.py')
                self.assertEqual(problems, [])

    def test_fuzzed_polygons(self):
        # random polygons of the kinds that find rounding trouble; many more with --fuzz
        for name, p in fuzzed(40).items():
            with self.subTest(name):
                self.assertEqual(check_polygon(p['x'], p['y'], False, n_points=300)['problems'], [])


if __name__ == '__main__':
    unittest.main()
