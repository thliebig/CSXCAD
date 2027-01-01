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

#include "CSPrimCurve.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimCurve::CSPrimCurve(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(ID,paraSet,prop)
{
	Type=CURVE;
	PrimTypeName = std::string("Curve");
}

CSPrimCurve::CSPrimCurve(CSPrimCurve* primCurve, CSProperties *prop) : CSPrimitives(primCurve,prop)
{
	Type=CURVE;
	for (size_t i=0;i<primCurve->points.size();++i)
		points.push_back(new ParameterCoord(primCurve->points.at(i)));
	PrimTypeName = std::string("Curve");
}

CSPrimCurve::CSPrimCurve(ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(paraSet,prop)
{
	Type=CURVE;
	PrimTypeName = std::string("Curve");
}


CSPrimCurve::~CSPrimCurve()
{
	for (size_t i=0;i<points.size();++i)
		delete points.at(i);
	points.clear();
}

size_t CSPrimCurve::AddPoint(double coords[])
{
	Invalidate();
	points.push_back(new ParameterCoord(clParaSet,coords));
	return points.size();
}

void CSPrimCurve::SetCoord(size_t point_index, int nu, double val)
{
	if (point_index>=GetNumberOfPoints()) return;
	if ((nu<0) || (nu>2)) return;
	Invalidate();
	points.at(point_index)->SetValue(nu,val);
}

void CSPrimCurve::SetCoord(size_t point_index, int nu, std::string val)
{
	if (point_index>=GetNumberOfPoints()) return;
	if ((nu<0) || (nu>2)) return;
	Invalidate();
	points.at(point_index)->SetValue(nu,val);
}

bool CSPrimCurve::GetPoint(size_t point_index, double point[3])
{
	if (point_index>=GetNumberOfPoints()) return false;
	point[0] = points.at(point_index)->GetValue(0);
	point[1] = points.at(point_index)->GetValue(1);
	point[2] = points.at(point_index)->GetValue(2);
	return true;
}

bool CSPrimCurve::GetPoint(size_t point_index, double* point, CoordinateSystem c_system, bool transform)
{
	if (point_index>=GetNumberOfPoints()) return false;
	point[0] = points.at(point_index)->GetCoordValue(0,c_system);
	point[1] = points.at(point_index)->GetCoordValue(1,c_system);
	point[2] = points.at(point_index)->GetCoordValue(2,c_system);
	if (transform)
		TransformCoords(point, false, c_system);
	return true;
}

void CSPrimCurve::ClearPoints()
{
	Invalidate();
	for (size_t i=0;i<points.size();++i)
		delete points.at(i);
	points.clear();
}

void CSPrimCurve::CalcBoundBox()
{
	bool accurate=false;
	m_BoundBox_CoordSys = CARTESIAN;
	for (int n=0;n<6;++n) m_BoundBox[n] = 0;
	for (size_t i=0;i<points.size();++i)
	{
		const double* p = points.at(i)->GetCartesianCoords();
		for (int n=0;n<3;++n)
		{
			m_BoundBox[2*n] = (i==0) ? p[n] : std::min(m_BoundBox[2*n], p[n]);
			m_BoundBox[2*n+1] = (i==0) ? p[n] : std::max(m_BoundBox[2*n+1], p[n]);
		}
	}
	m_Dimension = (points.size()<=1) ? 0 : 1;
	m_BoundBoxValid = accurate;
}

bool CSPrimCurve::AddGeometry(CSTriangles& tri, double tol)
{
	UNUSED(tol);
	std::vector<double> line;
	for (ParameterCoord* point : points)
	{
		const double* p = point->GetCartesianCoords();
		line.insert(line.end(), p, p+3);
	}
	tri.AddPath(line);
	return false;
}

bool CSPrimCurve::IsInside(const double* /*Coord*/, double /*tol*/)
{
	//this is a 1D-object, you can never be inside...
	return false;
}


bool CSPrimCurve::Update(std::string *ErrStr)
{
	bool bOK=true;
	for (size_t i=0;i<GetNumberOfPoints();++i)
	{
		bool isOK = points.at(i)->Evaluate(ErrStr);
		if (isOK==false && ErrStr!=NULL)
		{
			std::stringstream stream;
			stream << std::endl << "Error in " << PrimTypeName << " (ID: " << uiID << "): ";
			ErrStr->append(stream.str());
		}
		points.at(i)->SetCoordinateSystem(m_PrimCoordSystem, m_MeshType);
		bOK &= isOK;
	}

	//update local bounding box
	CalcBoundBox();

	return bOK;
}

bool CSPrimCurve::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimitives::Write2XML(elem,parameterised);

	for (size_t i=0;i<points.size();++i)
	{
		TiXmlElement VT("Vertex");
		points.at(i)->Write2XML(&VT,parameterised);
		elem.InsertEndChild(VT);
	}
	return true;
}

bool CSPrimCurve::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimitives::ReadFromXML(root)==false) return false;

	TiXmlElement *VT=root.FirstChildElement("Vertex");
	if (points.size()!=0) return false;
	ParameterCoord *newPoint;
	while (VT)
	{
		newPoint = new ParameterCoord(clParaSet);
		if (newPoint->ReadFromXML(VT))
			points.push_back(newPoint);
		else
			delete newPoint;
		VT=VT->NextSiblingElement("Vertex");
	};

	return true;
}
