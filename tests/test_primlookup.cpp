/*
*	Copyright (C) 2026 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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
  Test that GetPrimitivesByBoundBox() finds what IsInside() accepts: also a
  primitive that only the drawing tolerance or a full turn of the angle brings
  into the box. Test the warnings of WarnUnusedPrimitves(). And test that a
  polygon looks at all edges near a point, and at few others.

  Build with -DCSXCAD_BUILD_TESTS=ON and run it through ctest:

    cmake -DCSXCAD_BUILD_TESTS=ON <the usual options> ..
    make && ctest --output-on-failure

  Exits non-zero and prints "FAIL: ..." per failed check.
*/

#include "ContinuousStructure.h"
#include "CSPrimBox.h"
#include "CSPrimPolygon.h"
#include "CSPropConductingSheet.h"
#include "CSPropExcitation.h"
#include "CSPropLorentzMaterial.h"
#include "CSPropMetal.h"

#include <algorithm>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cout << "FAIL: " << msg << "\n"; ++fails; } } while (0)

// is a box primitive found in the box "query", in a structure with the drawing tolerance tol
static bool Found(CoordinateSystem cs, const double prim[6], const double query[6], double tol)
{
	ContinuousStructure csx;
	csx.SetCoordInputType(cs);
	csx.SetDrawingTolerance(tol);
	CSPropMetal* metal = new CSPropMetal(csx.GetParameterSet());
	csx.AddProperty(metal);
	CSPrimBox* box = new CSPrimBox(csx.GetParameterSet(), metal);
	for (int n=0;n<6;++n)
		box->SetCoord(n, prim[n]);
	csx.Update();
	return csx.GetPrimitivesByBoundBox(query).size()==1;
}

//! What WarnUnusedPrimitves() prints
static std::string Warnings(ContinuousStructure& csx)
{
	std::stringstream out;
	csx.WarnUnusedPrimitves(out);
	return out.str();
}

static void TestDescription()
{
	ContinuousStructure csx;
	CSPropMetal* metal = new CSPropMetal(csx.GetParameterSet());
	metal->SetName("copper");
	csx.AddProperty(metal);
	CSPrimBox* box = new CSPrimBox(csx.GetParameterSet(), metal);
	const std::string name = "Box (ID: " + std::to_string(box->GetID()) + ")";
	CHECK(Warnings(csx)=="Warning: Unused primitive: " + name + " of 'copper'!\n", "wrong text: " << Warnings(csx));
	CSPrimBox alone(csx.GetParameterSet(), NULL);
	alone.SetID(7);
	CHECK(alone.GetDescription()=="Box (ID: 7)", "wrong without a property: " << alone.GetDescription());
}

//! A box from x=y=0 to 4 that counts how often it is asked for a point
class CountingBox : public CSPrimBox
{
public:
	CountingBox(CSProperties* prop, double z0, double z1, int prio=10) : CSPrimBox(prop->GetParameterSet(), prop)
	{
		const double coords[6] = {0,4, 0,4, z0,z1};
		for (int n=0;n<6;++n)
			SetCoord(n, coords[n]);
		SetPriority(prio);
	}
	virtual bool IsInside(const double* coord, double tol=0) {++asked; return CSPrimBox::IsInside(coord, tol);}
	int asked = 0;
};

//! The warning about equal priorities after a lookup at (2, 0.5, z)
static std::string LookUp(ContinuousStructure& csx, double z, bool update=true, bool mark=true)
{
	const double p[3] = {2, 0.5, z};
	if (update)
		csx.Update();
	csx.GetPropertyByCoordPriority(p, csx.GetAllPrimitives(true), mark);
	const std::string text = Warnings(csx);
	const size_t start = text.find("Warning: Box");
	return start==std::string::npos ? "" : text.substr(start);
}

static void TestTieWarning()
{
	ContinuousStructure csx;
	ParameterSet* ps = csx.GetParameterSet();
	csx.SetDrawingTolerance(0.25);
	CSPropMaterial* laminate = new CSPropMaterial(ps);
	CSPropMetal* metal = new CSPropMetal(ps);
	CSPropConductingSheet* sheet = new CSPropConductingSheet(ps);
	CSPropExcitation* source = new CSPropExcitation(ps);
	CSPropLorentzMaterial* lorentz = new CSPropLorentzMaterial(ps);
	CSPropMaterial* mask = new CSPropMaterial(ps);
	for (CSProperties* prop : {(CSProperties*)laminate, (CSProperties*)metal, (CSProperties*)sheet, (CSProperties*)source,
	                           (CSProperties*)lorentz, (CSProperties*)mask})
		csx.AddProperty(prop);
	laminate->SetName("laminate");
	mask->SetName("mask");

	// two overlapping boxes of equal priority, each pair in its own place
	const struct {CSProperties *first, *second; bool tie;} pairs[] = {
		{laminate, mask, true}, {laminate, lorentz, true}, {laminate, metal, true}, {sheet, mask, true},
		{laminate, laminate, false}, {metal, sheet, false}, {laminate, source, false}, {source, mask, false}};
	double z = 0;
	for (const auto& pair : pairs)
	{
		new CountingBox(pair.first, z, z+1);
		new CountingBox(pair.second, z, z+1);
		CHECK(LookUp(csx, z+0.5).empty()!=pair.tie, "pair at z=" << z << ": " << LookUp(csx, z+0.5));
		z += 4;
	}
	// a tie counts only for the primitive that wins
	new CountingBox(metal, 0, 1, 20);
	CHECK(LookUp(csx, 0.5).empty(), "a tie below another primitive: " << LookUp(csx, 0.5));

	// two that touch at z=101
	CountingBox* low = new CountingBox(laminate, 100, 101);
	new CountingBox(laminate, 200, 201); // between the two in the list
	CountingBox* high = new CountingBox(mask, 101, 102);
	CHECK(LookUp(csx, 101, true, false).empty() && (high->asked==0), "a lookup that marks nothing looks for a tie");
	CHECK(!LookUp(csx, 100.75).empty() && !LookUp(csx, 101.25).empty(), "at the tolerance: shared");
	CHECK(LookUp(csx, 100.7499).empty() && LookUp(csx, 101.2501).empty(), "beyond the tolerance: not shared");
	const std::string text = "Warning: Box (ID: " + std::to_string(low->GetID()) + ") of 'laminate' and Box (ID: "
		+ std::to_string(high->GetID()) + ") of 'mask' have the same priority 10 and share the point (2, 0.5, 101). "
		"Give them different priorities. There may be more such pairs.\n";
	CHECK(LookUp(csx, 101)==text, "wrong text: " << LookUp(csx, 101));

	// the first tie stays, whatever happens to its primitives; nobody looks for another one
	high->asked = 0;
	CHECK((LookUp(csx, 100.9, false)==text) && (high->asked==0), "a second search: " << LookUp(csx, 100.9, false));
	delete high;
	CHECK(LookUp(csx, 101, false)==text, "without one of the two: " << LookUp(csx, 101, false));
	csx.clear();
	CHECK(Warnings(csx).empty(), "after clear(): " << Warnings(csx));
}

//! A polygon in the plane z=0 that shows its strips
class StripPolygon : public CSPrimPolygon
{
public:
	StripPolygon(ContinuousStructure& csx) : CSPrimPolygon(csx.GetParameterSet(), NULL) {SetNormDir(2);}
	using CSPrimPolygon::m_Strips;
};

//! Is (px, py) inside the polygon of the vertices c (x1, y1, x2, ..) or within tol of an edge: looks at all edges
static bool Inside(const std::vector<double>& c, double px, double py, double tol)
{
	int turns = 0;
	for (size_t i=0;i<c.size();i+=2)
	{
		const size_t next = (i+2)%c.size();
		const double x = px-c[i], y = py-c[i+1], dx = c[next]-c[i], dy = c[next+1]-c[i+1];
		const double len2 = dx*dx+dy*dy;
		const double t = len2>0 ? std::max(0.0, std::min(1.0, (x*dx+y*dy)/len2)) : 0;
		if ((x-t*dx)*(x-t*dx)+(y-t*dy)*(y-t*dy)<=tol*tol)
			return true;
		if ((y<0)!=(y<dy))
			turns += (dx*y-dy*x>0) ? 1 : -1;
	}
	return turns!=0;
}

static void TestPolygon()
{
	ContinuousStructure csx;
	std::mt19937 random(1);
	// polygons of vertices on a raster, which cross and touch themselves, every other one with edges that rise by
	// one at most, for more strips; points on the raster and half way between
	for (int n=0;n<400;++n)
	{
		StripPolygon poly(csx);
		std::vector<double> c;
		const int count = 1+random()%30, rise = n%2 ? 1 : 7;
		int y = random()%8;
		for (int i=0;i<count;++i)
		{
			c.push_back(random()%8);
			c.push_back(y);
			y = std::max(0, std::min(7, y+(int)(random()%(2*rise+1))-rise));
		}
		for (double val : c)
			poly.AddCoord(val);
		int wrong = 0;
		for (int k=0;k<100;++k)
		{
			if (k==50)
				poly.SetCoord(1, c[1] = random()%8);
			const double p[3] = {random()%19*0.5-1, random()%19*0.5-1, 0}, tol = 1e-9+random()%3*0.4;
			wrong += poly.IsInside(p, tol)!=Inside(c, p[0], p[1], tol);
		}
		CHECK(wrong==0, "polygon " << n << " with " << count << " vertices: " << wrong << " of 100 points are wrong");
	}

	// a zigzag from y=100 to 200: 25 strips, each with its 4 edges, the one that ends where it starts, and the closing one
	StripPolygon zigzag(csx), comb(csx), bar(csx), huge(csx), tiny(csx);
	for (int n=0;n<=100;++n)
	{
		zigzag.AddCoord(n%2);
		zigzag.AddCoord(100+n);
		comb.AddCoord(n);
		comb.AddCoord(n%2);
		tiny.AddCoord(n%2);
		tiny.AddCoord(n*1e-320);
	}
	zigzag.Update();
	CHECK(zigzag.m_Strips.size()==25, "wrong number of strips: " << zigzag.m_Strips.size());
	for (size_t n=0;n<zigzag.m_Strips.size();++n)
		CHECK(zigzag.m_Strips[n].size()==(n ? 6 : 5), "strip " << n << " has " << zigzag.m_Strips[n].size() << " edges");
	comb.Update();
	CHECK(comb.m_Strips.size()==1, "every edge of the comb would be in " << comb.m_Strips.size() << " strips");
	for (double val : {0,0, 0,1, 1,1, 2,1, 3,1, 3,0, 2,0, 1,0})
		bar.AddCoord(val);
	bar.Update();
	CHECK(bar.m_Strips.size()==2, "a bar of 8 vertices, 2 of its edges upright, has " << bar.m_Strips.size() << " strips");
	for (double val : {0.0,0.0, 8e307,0.0, 0.0,8e307})
		huge.AddCoord(val);
	huge.Update();
	CHECK(huge.m_Strips.size()==1, "a huge triangle has " << huge.m_Strips.size() << " strips");
	tiny.Update();
	CHECK(tiny.m_Strips[0].size()==101, "the first strip of a tiny zigzag has " << tiny.m_Strips[0].size() << " edges");

	// with the edges of its strip in other strips, a vertex is not found: no other strip is searched
	const double vertex[3] = {1, 149, 0};
	CHECK(zigzag.IsInside(vertex, 0.1), "a vertex must be inside");
	zigzag.m_Strips[0] = zigzag.m_Strips[24] = zigzag.m_Strips[12];
	zigzag.m_Strips[12].clear();
	CHECK(!zigzag.IsInside(vertex, 0.1), "a search in strips away from the point");

	CHECK(!StripPolygon(csx).IsInside(vertex, 1000), "a polygon without vertices has no inside");
}

int main()
{
	const double tol = 1e-3;

	// a sheet at z=0.3, the box starts a rounding error above it
	const double sheet[6] = {0,10, 0,10, 0.3,0.3};
	const double above[6] = {4,6, 4,6, 0.1+0.2,5};
	CHECK(Found(CARTESIAN, sheet, above, tol), "a sheet within the tolerance of the box must be found");
	CHECK(!Found(CARTESIAN, sheet, above, 0), "without a tolerance the sheet is outside of the box");
	const double away[6] = {4,6, 4,6, 0.302,5};
	CHECK(!Found(CARTESIAN, sheet, away, tol), "a sheet further away than the tolerance must be left out");

	// a sheet at the angle 1: the tolerance is a length, at radius 0.1 it covers an angle of 0.01
	const double fan[6] = {0,10, 1,1, 0,10};
	const double inner[6] = {0.1,0.2, 1.009,2, 4,6};
	const double outer[6] = {5,6, 1.009,2, 4,6};
	const double axis[6] = {0,0.2, 1.5,2, 4,6};
	CHECK(Found(CYLINDRICAL, fan, inner, tol), "the angle of the tolerance must follow from the smallest radius");
	CHECK(!Found(CYLINDRICAL, fan, outer, tol), "at a large radius the tolerance is a small angle");
	CHECK(Found(CYLINDRICAL, fan, axis, tol), "at the axis any angle is within the tolerance");

	// an angle repeats every full turn
	const double pi = 3.14159265358979323846;
	const double sector[6] = {0,10, -0.5,-0.2, 0,10};
	const double same[6] = {4,6, 2*pi-0.4,2*pi-0.3, 4,6};
	const double other[6] = {4,6, 0.1,2*pi-0.6, 4,6};
	const double turns[6] = {4,6, -4*pi-0.4,-4*pi-0.3, 4,6};
	CHECK(Found(CYLINDRICAL, sector, same, tol), "a sector at a negative angle must be found a full turn further");
	CHECK(Found(CYLINDRICAL, sector, turns, tol), "a sector must be found some turns away");
	CHECK(!Found(CYLINDRICAL, sector, other, tol), "a sector must be left out of a box in the rest of the turn");
	CHECK(!Found(CARTESIAN, sector, same, tol), "y does not repeat");

	// a box of one full turn or more holds every sector; rounding must not lose the last but one
	for (int n=3;n<100;++n)
	{
		const double step = 2*pi/n;
		const double lastButOne[6] = {0,10, (n-2)*step,(n-1)*step, 0,10};
		const double allAngles[6] = {0,1, -step,(n+1)*step, 4,6};
		CHECK(Found(CYLINDRICAL, lastButOne, allAngles, tol), "sector " << n-1 << " of " << n << " was lost");
	}

	TestDescription();
	TestTieWarning();
	TestPolygon();

	if (fails)
	{
		std::cout << fails << " check(s) failed\n";
		return 1;
	}
	std::cout << "all checks passed\n";
	return 0;
}
