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
  into the box. And test the warnings of WarnUnusedPrimitves().

  Build with -DCSXCAD_BUILD_TESTS=ON and run it through ctest:

    cmake -DCSXCAD_BUILD_TESTS=ON <the usual options> ..
    make && ctest --output-on-failure

  Exits non-zero and prints "FAIL: ..." per failed check.
*/

#include "ContinuousStructure.h"
#include "CSPrimBox.h"
#include "CSPropMetal.h"

#include <iostream>
#include <sstream>
#include <string>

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

	if (fails)
	{
		std::cout << fails << " check(s) failed\n";
		return 1;
	}
	std::cout << "all checks passed\n";
	return 0;
}
