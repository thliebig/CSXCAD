/*
*	Copyright (C) 2008-2012 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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

#include <sstream>
#include <iostream>
#include <limits>
#include "tinyxml.h"
#include "stdint.h"

#include "CSPrimLinPoly.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimLinPoly::CSPrimLinPoly(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimPolygon(ID,paraSet,prop)
{
	Type=LINPOLY;
	extrudeLength.SetParameterSet(paraSet);
	PrimTypeName = std::string("LinPoly");
}

CSPrimLinPoly::CSPrimLinPoly(CSPrimLinPoly* primLinPoly, CSProperties *prop) : CSPrimPolygon(primLinPoly,prop)
{
	Type=LINPOLY;
	extrudeLength.Copy(&primLinPoly->extrudeLength);
	PrimTypeName = std::string("LinPoly");
}

CSPrimLinPoly::CSPrimLinPoly(ParameterSet* paraSet, CSProperties* prop) : CSPrimPolygon(paraSet,prop)
{
	Type=LINPOLY;
	extrudeLength.SetParameterSet(paraSet);
	PrimTypeName = std::string("LinPoly");
}


CSPrimLinPoly::~CSPrimLinPoly()
{
}


void CSPrimLinPoly::SetLength(double val)
{
	Invalidate();
	extrudeLength.SetValue(val);
}

void CSPrimLinPoly::SetLength(const std::string val)
{
	Invalidate();
	extrudeLength.SetValue(val);
}

void CSPrimLinPoly::CalcBoundBox()
{
	CSPrimPolygon::CalcBoundBox();

	double len = extrudeLength.GetValue();

	if (len>0)
	{
		m_BoundBox[2*m_NormDir] = Elevation.GetValue();
		m_BoundBox[2*m_NormDir+1] = m_BoundBox[2*m_NormDir] + len;
	}
	else
	{
		m_BoundBox[2*m_NormDir+1] = Elevation.GetValue();
		m_BoundBox[2*m_NormDir] = m_BoundBox[2*m_NormDir+1] + len;
	}
	// the extrusion adds a dimension
	if (len!=0)
		m_Dimension = std::min(m_Dimension+1, 3);
}

bool CSPrimLinPoly::IsInside(const double* Coord, double tol)
{
	if (Coord==NULL) return false;
	double coords[3]={Coord[0],Coord[1],Coord[2]};
	if (m_Transform && Type==LINPOLY)
	{
		TransformCoords(coords,true, m_MeshType);
		tol = LocalTolerance(tol);
	}
	return CSPrimPolygon::IsInside(coords, tol);
}


bool CSPrimLinPoly::Update(std::string *ErrStr)
{
	int EC=0;

	bool bOK=true;

	EC=extrudeLength.Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		bOK=false;
		std::stringstream stream;
		stream << std::endl << "Error in Polygon Elevation (ID: " << uiID << "): ";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}

	// last, as it stores the bounding box, which needs the length too
	if (!CSPrimPolygon::Update(ErrStr))
		bOK=false;

	return bOK;
}

bool CSPrimLinPoly::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimPolygon::Write2XML(elem,parameterised);

	WriteTerm(extrudeLength,elem,"Length",parameterised);
	return true;
}

bool CSPrimLinPoly::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimPolygon::ReadFromXML(root)==false) return false;

	TiXmlElement *elem = root.ToElement();
	if (elem==NULL) return false;
	if (ReadTerm(extrudeLength,*elem,"Length")==false) return false;

	return true;
}

bool CSPrimLinPoly::AddGeometry(CSTriangles& tri, double tol)
{
	double len = extrudeLength.GetValue();
	if (len==0)
		return CSPrimPolygon::AddGeometry(tri, tol);
	std::vector<double> u, v;
	std::vector<std::vector<size_t>> loops;
	std::vector<size_t> tris;
	const int dim = PointsDimension();
	// a single point: extruded, a line
	if (dim==0)
	{
		Ring(u, v);
		if (u.empty())
			return false;
		double p[3];
		p[m_NormDir] = Elevation.GetValue();
		p[(m_NormDir+1)%3] = u[0];
		p[(m_NormDir+2)%3] = v[0];
		std::vector<double> line(p, p+3);
		p[m_NormDir] += len;
		line.insert(line.end(), p, p+3);
		tri.AddPath(line);
		return false;
	}
	// points on a line: the closed path covers the segment between the two furthest apart, extruded a
	// wall (a sheet, once, not there and back)
	bool line = (dim==1);
	if (line)
	{
		size_t i0, i1;
		Ring(u, v);
		LineEnds(u, v, i0, i1);
		loops.push_back({i0, i1});
	}
	else if (!Region(u, v, loops, tris))
		return false;
	size_t t0 = tri.GetNumTriangles();
	// each point in use at both ends
	std::vector<unsigned int> bottom(u.size(), 0), top(u.size(), 0);
	std::vector<bool> has(u.size(), false);
	auto add = [&](size_t i) {
		if (has[i])
			return;
		double p[3];
		p[(m_NormDir+1)%3] = u[i];
		p[(m_NormDir+2)%3] = v[i];
		p[m_NormDir] = Elevation.GetValue();
		bottom[i] = tri.AddVertex(p);
		p[m_NormDir] += len;
		top[i] = tri.AddVertex(p);
		has[i] = true;
	};
	// the polygon at both ends, and walls along the loops around it, so that they meet
	for (size_t t=0; t<tris.size(); t+=3)
	{
		for (size_t c=0; c<3; ++c)
			add(tris[t+c]);
		tri.AddTriangle(top[tris[t]], top[tris[t+1]], top[tris[t+2]]);
		tri.AddTriangle(bottom[tris[t]], bottom[tris[t+2]], bottom[tris[t+1]]);
	}
	for (const std::vector<size_t>& L : loops)
		for (size_t k=0; k<(line ? 1 : L.size()); ++k)
		{
			size_t a = L[k], b = L[(k+1)%L.size()];
			add(a);
			add(b);
			tri.AddQuad(bottom[a], bottom[b], top[b], top[a]);
		}
	// as built the outline's walls face out and a hole's walls into the hole, along a positive length
	if (!line && (tri.Volume(t0)<0))
		tri.Flip(t0);
	return true;
}
