/*
*	Copyright (C) 2026 Kevin Juszczyk
*
*	This program is free software: you can redistribute it and/or modify
*	it under the terms of the GNU Lesser General Public License as published
*	by the Free Software Foundation, either version 3 of the License, or
*	(at your option) any later version.
*
*	This program is distributed in the hope that it will be useful,
*	but WITHOUT ANY WARRANTY; without even the implied warranty of
*	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*	GNU Lesser General Public License for more details.
*
*	You should have received a copy of the GNU Lesser General Public License
*	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/*
  Tests for GetPrimitivesByBoundBox() and the bounding box it relies on.

  openEMS looks up the material of each mesh cell among the primitives that
  GetPrimitivesByBoundBox() returns for a box around the cell. A primitive left
  out that contains a point of the box gives a wrong material; one kept that
  cannot contain any costs a test per lookup, which adds up to most of the setup
  time of a model with many polygons. InsertEdges2Grid() also takes a box flagged
  exact as it is, so the flag must not claim more than the box holds.

  Build with -DCSXCAD_BUILD_TESTS=ON and run it through ctest:

    cmake -DCSXCAD_BUILD_TESTS=ON <the usual options> ..
    make && ctest --output-on-failure

  Exits non-zero and prints "FAIL: ..." per failed check.
*/

#define _USE_MATH_DEFINES   // M_PI with MSVC

#include "ContinuousStructure.h"
#include "CSPropMaterial.h"
#include "CSPrimBox.h"
#include "CSPrimPolygon.h"
#include "CSPrimLinPoly.h"
#include "CSPrimRotPoly.h"
#include "CSRectGrid.h"
#include "CSTransform.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cout << "FAIL: " << msg << "\n"; ++fails; } } while (0)

static bool listed(const std::vector<CSPrimitives*>& v, CSPrimitives* p)
{
	return std::find(v.begin(), v.end(), p) != v.end();
}

//! A small linear congruential generator: the same points on every platform
static unsigned int g_seed = 12345;
static double rnd(double a, double b)
{
	g_seed = g_seed*1103515245u + 12345u;
	return a + (b-a)*((g_seed>>8) & 0xffffff)/double(0xffffff);
}

static CSPropMaterial* material(ContinuousStructure& csx)
{
	CSPropMaterial* mat = new CSPropMaterial(csx.GetParameterSet());
	csx.AddProperty(mat);
	return mat;
}

//! A polygon of n corners around (cx,cy) in the plane of normDir, radii between r/2 and r: not convex
template<class T> static T* polygon(ContinuousStructure& csx, int normDir, double elev, double cx, double cy, double r, int n)
{
	T* p = new T(csx.GetParameterSet(), material(csx));
	p->SetNormDir(normDir);
	p->SetElevation(elev);
	for (int i=0;i<n;++i)
	{
		double a = 2*M_PI*i/n, rr = rnd(0.5*r, r);
		p->AddCoord(cx + rr*cos(a));
		p->AddCoord(cy + rr*sin(a));
	}
	return p;
}

int main()
{
	// ---- 1. what is left out of a box, and what is not
	{
		ContinuousStructure csx;
		CSPrimPolygon* poly = new CSPrimPolygon(csx.GetParameterSet(), material(csx));   // unit square at z=1
		poly->SetNormDir(2);
		poly->SetElevation(1.0);
		double sq[8] = {0,0, 1,0, 1,1, 0,1};
		for (int i=0;i<8;++i) poly->AddCoord(sq[i]);

		CSPrimLinPoly* lin = new CSPrimLinPoly(csx.GetParameterSet(), material(csx));    // unit square, z from 2 to 3
		lin->SetNormDir(2);
		lin->SetElevation(2.0);
		lin->SetLength(1.0);
		for (int i=0;i<8;++i) lin->AddCoord(sq[i]);

		// rectangle x 4..5, z 0..1 in the plane y=0, swept around the z axis: a ring of radius 4..5
		CSPrimRotPoly* rot = new CSPrimRotPoly(csx.GetParameterSet(), material(csx));
		rot->SetNormDir(1);
		rot->SetRotAxisDir(2);
		rot->SetAngle(0, 0.0);
		rot->SetAngle(1, 2*M_PI);
		double rect[8] = {0,4, 1,4, 1,5, 0,5};   // (z, x)
		for (int i=0;i<8;++i) rot->AddCoord(rect[i]);

		CSPrimPolygon* moved = new CSPrimPolygon(csx.GetParameterSet(), material(csx));  // unit square at z=0, moved to x 10..11
		moved->SetNormDir(2);
		moved->SetElevation(0.0);
		for (int i=0;i<8;++i) moved->AddCoord(sq[i]);
		double shift[3] = {10,0,0};
		moved->GetTransform()->Translate(shift);

		csx.Update();

		double far[6] = {5,6, 5,6, 0.5,1.5};
		CHECK(!listed(csx.GetPrimitivesByBoundBox(far), poly), "a polygon away from the box must be left out");
		CHECK(!listed(csx.GetPrimitivesByBoundBox(far), lin), "a linear polygon away from the box must be left out");
		double onPoly[6] = {0.2,0.3, 0.2,0.3, 0.9,1.1};
		CHECK(listed(csx.GetPrimitivesByBoundBox(onPoly), poly), "a polygon through the box must be kept");
		double inLin[6] = {0.4,0.6, 0.4,0.6, 2.4,2.6};
		CHECK(listed(csx.GetPrimitivesByBoundBox(inLin), lin), "a linear polygon must be kept along all of its length");

		double p[3] = {-4.5, 0, 0.5};
		double atRing[6] = {-4.6,-4.4, -0.1,0.1, 0.4,0.6};
		CHECK(rot->IsInside(p), "the ring must contain (-4.5, 0, 0.5)");
		CHECK(listed(csx.GetPrimitivesByBoundBox(atRing), rot), "a rotational polygon must be kept where it was swept to");

		double q[3] = {10.5, 0.5, 0};
		double atMoved[6] = {10.4,10.6, 0.4,0.6, -0.1,0.1};
		CHECK(moved->IsInside(q), "the moved square must contain (10.5, 0.5, 0)");
		CHECK(listed(csx.GetPrimitivesByBoundBox(atMoved), moved), "a transformed polygon must be kept");
	}

	// ---- 2. the priority lookup among the kept primitives finds what the lookup among all finds,
	//         at random points in random boxes around them; a smaller box within finds its primitives among
	//         those of the larger one, in the same order
	{
		ContinuousStructure csx;
		csx.SetDrawingTolerance(1e-6);
		struct Flat { int dir; double e, cx, cy, r; };
		std::vector<Flat> flat;
		for (int i=0;i<40;++i)
		{
			int dir = i%3;
			double e = rnd(-8, 8), cx = rnd(-8, 8), cy = rnd(-8, 8), r = rnd(0.5, 4);
			CSPrimitives* prim = NULL;
			switch (i%4)
			{
			case 0:
				prim = polygon<CSPrimPolygon>(csx, dir, e, cx, cy, r, 3+i%9);
				flat.push_back({dir, e, cx, cy, r});
				break;
			case 1:
			{
				CSPrimLinPoly* lp = polygon<CSPrimLinPoly>(csx, dir, e, cx, cy, r, 3+i%7);
				lp->SetLength(rnd(-4, 4));
				prim = lp;
				break;
			}
			case 2:
			{
				// a polygon off the axis (dir), in a plane through it, swept by part of a turn
				double rad = rnd(2, 6), ax = rnd(-4, 4), size = rnd(0.5, 1.5);
				CSPrimRotPoly* rp = polygon<CSPrimRotPoly>(csx, (dir+1)%3, 0, rad, ax, size, 3+i%5);
				rp->SetRotAxisDir(dir);
				double a0 = rnd(0, 2*M_PI);
				rp->SetAngle(0, a0);
				rp->SetAngle(1, a0+rnd(0.5, 2*M_PI));
				prim = rp;
				break;
			}
			default:
			{
				CSPrimBox* b = new CSPrimBox(csx.GetParameterSet(), material(csx));
				for (int n=0;n<3;++n)
				{
					double c = rnd(-8, 8), h = rnd(0.2, 3);
					b->SetCoord(2*n, c-h);
					b->SetCoord(2*n+1, c+h);
				}
				prim = b;
			}
			}
			prim->SetPriority(i);
		}
		csx.Update();
		std::vector<CSPrimitives*> all = csx.GetAllPrimitives(true);

		size_t wrong = 0, inside = 0, keptPoly = 0, nPoly = 0, wrongList = 0;
		for (size_t i=0;i<all.size();++i)
			nPoly += (all[i]->GetType()==CSPrimitives::POLYGON) || (all[i]->GetType()==CSPrimitives::LINPOLY);
		const int N = 30000;
		for (int k=0;k<N;++k)
		{
			double p[3], box[6];
			for (int n=0;n<3;++n)
				p[n] = rnd(-10, 10);
			if (k%3==0)
			{
				// in the plane of a flat polygon, where else no point would be
				const Flat& f = flat[(k/3)%flat.size()];
				p[f.dir] = f.e;
				p[(f.dir+1)%3] = f.cx + rnd(-f.r, f.r);
				p[(f.dir+2)%3] = f.cy + rnd(-f.r, f.r);
			}
			for (int n=0;n<3;++n)
			{
				double h = rnd(0.01, 2);
				box[2*n] = p[n] - rnd(0.01, h);
				box[2*n+1] = p[n] + rnd(0.01, h);
			}
			std::vector<CSPrimitives*> v = csx.GetPrimitivesByBoundBox(box, true);
			double in[6];
			for (int n=0;n<3;++n)
			{
				in[2*n] = p[n] - 0.1*(p[n]-box[2*n]);
				in[2*n+1] = p[n] + 0.1*(box[2*n+1]-p[n]);
			}
			wrongList += (csx.GetPrimitivesByBoundBox(in, v) != csx.GetPrimitivesByBoundBox(in, true));
			for (size_t i=0;i<v.size();++i)
				keptPoly += (v[i]->GetType()==CSPrimitives::POLYGON) || (v[i]->GetType()==CSPrimitives::LINPOLY);
			CSProperties* a = csx.GetPropertyByCoordPriority(p, all);
			CSProperties* b = csx.GetPropertyByCoordPriority(p, v);
			inside += (a != NULL);
			wrong += (a != b);
		}
		CHECK(wrong == 0, wrong << " of " << N << " points found another primitive among those kept for their box");
		CHECK(wrongList == 0, wrongList << " of " << N << " boxes found others among the primitives of a larger box");
		CHECK(inside > N/10, "too few points in a primitive (" << inside << " of " << N << ") for the check to mean much");
		CHECK(keptPoly < N*nPoly/2, "the boxes keep " << keptPoly/double(N) << " of " << nPoly << " polygons on average");
	}

	// ---- 3. InsertEdges2Grid() adds the edges of a box flagged exact: those of a linear polygon, but none
	//         of a transformed polygon or of one in a cylindrical mesh, whose vertex box is elsewhere
	{
		double sq[8] = {5,0, 6,0, 6,1, 5,1};
		ContinuousStructure csx;
		CSPrimLinPoly* lin = new CSPrimLinPoly(csx.GetParameterSet(), material(csx));    // x 5..6, z from 2 down to 1
		lin->SetNormDir(2);
		lin->SetElevation(2.0);
		lin->SetLength(-1.0);
		for (int i=0;i<8;++i) lin->AddCoord(sq[i]);
		double sq7[8] = {7,0, 8,0, 8,1, 7,1};
		CSPrimPolygon* moved = new CSPrimPolygon(csx.GetParameterSet(), material(csx));  // x 7..8 at z=3, moved to x 17..18
		moved->SetNormDir(2);
		moved->SetElevation(3.0);
		for (int i=0;i<8;++i) moved->AddCoord(sq7[i]);
		double shift[3] = {10,0,0};
		moved->GetTransform()->Translate(shift);
		// given in cylindrical coordinates, which a polygon does not support (Update() warns): not exact either
		CSPrimPolygon* polar = new CSPrimPolygon(csx.GetParameterSet(), material(csx));
		polar->SetNormDir(2);
		polar->SetElevation(4.0);
		polar->SetCoordinateSystem(CYLINDRICAL);
		for (int i=0;i<8;++i) polar->AddCoord(sq7[i]);
		csx.Update();
		csx.InsertEdges2Grid(0);
		csx.InsertEdges2Grid(2);
		CSRectGrid* grid = csx.GetGrid();
		CHECK((grid->GetQtyLines(0)==2) && (grid->GetLine(0,0)==5) && (grid->GetLine(0,1)==6),
			"the x lines must be those of the linear polygon only (5, 6): " << grid->GetLinesAsString(0));
		CHECK((grid->GetQtyLines(2)==2) && (grid->GetLine(2,0)==1) && (grid->GetLine(2,1)==2),
			"the z lines must be those of the extrusion (1, 2): " << grid->GetLinesAsString(2));

		ContinuousStructure cyl;
		cyl.SetCoordInputType(CYLINDRICAL);
		CSPrimPolygon* poly = new CSPrimPolygon(cyl.GetParameterSet(), material(cyl));  // x 1..2, y 0..1: r 1..2.24
		poly->SetCoordinateSystem(CARTESIAN);
		poly->SetNormDir(2);
		double sq1[8] = {1,0, 2,0, 2,1, 1,1};
		for (int i=0;i<8;++i) poly->AddCoord(sq1[i]);
		cyl.Update();
		double p[3] = {1.45, 0.3, 0};   // r, a, z
		double atP[6] = {1.4,1.5, 0.25,0.35, -0.1,0.1};
		CHECK(poly->IsInside(p), "the polygon must contain (r 1.45, a 0.3, z 0)");
		CHECK(listed(cyl.GetPrimitivesByBoundBox(atP), poly), "a polygon in a cylindrical mesh must be kept");
		cyl.InsertEdges2Grid(0);
		CHECK(cyl.GetGrid()->GetQtyLines(0)==0, "the x extent of a polygon is not its radius: " << cyl.GetGrid()->GetLinesAsString(0));
	}

	// ---- 4. the primitives of a box in the order they were added, or by priority with equal ones in that order
	{
		ContinuousStructure csx;
		CSPropMaterial* mat = material(csx);
		std::vector<CSPrimitives*> added, high, low;
		for (int i=0;i<100;++i)    // many: std::sort still keeps the order of up to 16 (GCC) or 32 (MSVC)
		{
			added.push_back(new CSPrimBox(csx.GetParameterSet(), mat));
			added.back()->SetPriority(i%2);
			(i%2 ? high : low).push_back(added.back());
		}
		csx.Update();
		std::vector<CSPrimitives*> byPriority = high;
		byPriority.insert(byPriority.end(), low.begin(), low.end());
		double box[6] = {-1,1, -1,1, -1,1};
		CHECK(csx.GetPrimitivesByBoundBox(box)==added, "unsorted primitives must keep the order they were added in");
		CHECK(csx.GetPrimitivesByBoundBox(box, true)==byPriority, "primitives of equal priority must keep the order they were added in");
		CHECK(csx.GetPrimitivesByBoundBox(box, true, CSProperties::METAL).empty(), "a material is no metal");
	}

	if (fails)
	{
		std::cout << fails << " check(s) failed\n";
		return 1;
	}
	std::cout << "all checks passed\n";
	return 0;
}
