/*
*	Copyright (C) 2026 Roel Budé (roel.bude@proton.me)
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
  GetBoundBox() of a primitive stores its dimension. The primitive lookups call
  it, and openEMS runs them on several threads at once, while other threads ask
  GetDimension() whether a primitive is a sheet. The dimension must never show
  anything but its value meanwhile, as it did when it was counted up in place.

  The threads call GetBoundBox() for a while and the main thread checks every
  dimension it reads. Exits non-zero and prints "FAIL: ..." per failed check.
*/

#include "ContinuousStructure.h"
#include "CSPropMetal.h"
#include "CSPrimBox.h"
#include "CSPrimWire.h"

#include <atomic>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

static int fails = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::cout << "FAIL: " << msg << "\n"; ++fails; } } while (0)

//! Read the dimension of \a prim while threads call its GetBoundBox(), count the reads that are not \a dim
static void check_dimension(const char* name, CSPrimitives* prim, int dim)
{
	prim->Update();
	CHECK(prim->GetDimension()==dim, name << ": dimension " << prim->GetDimension() << ", expected " << dim);

	std::atomic<bool> stop(false);
	std::vector<std::thread> threads;
	for (int t=0; t<4; ++t)
		threads.emplace_back([&]() {
			double box[6];
			while (!stop)
				prim->GetBoundBox(box);
		});
	long reads = 0, wrong = 0;
	std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
	while (std::chrono::steady_clock::now() < end)
		for (int i=0; i<1000; ++i, ++reads)
			if (prim->GetDimension()!=dim)
				++wrong;
	stop = true;
	for (std::thread& t : threads)
		t.join();
	CHECK(wrong==0, name << ": " << wrong << " of " << reads << " reads during GetBoundBox() were not " << dim);
}

int main()
{
	ContinuousStructure csx;
	CSPropMetal* metal = new CSPropMetal(csx.GetParameterSet());
	csx.AddProperty(metal);

	// a sheet in the xy plane: counted up in place, it showed 0 and 1 meanwhile
	CSPrimBox* sheet = new CSPrimBox(csx.GetParameterSet(), metal);
	const double coords[6] = {0, 1, 0, 1, 0.5, 0.5};
	for (int i=0; i<6; ++i)
		sheet->SetCoord(i, coords[i]);
	check_dimension("2D box", sheet, 2);

	// a wire: first stored as the curve, 1, then as the wire, 3
	CSPrimWire* wire = new CSPrimWire(csx.GetParameterSet(), metal);
	double p0[3] = {0, 0, 0}, p1[3] = {1, 0, 0};
	wire->AddPoint(p0);
	wire->AddPoint(p1);
	wire->SetWireRadius(0.1);
	check_dimension("wire", wire, 3);

	if (fails)
		std::cout << fails << " check(s) failed\n";
	else
		std::cout << "all checks passed\n";
	return fails ? 1 : 0;
}
