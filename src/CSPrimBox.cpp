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
#include <utility>
#include <limits>
#include "tinyxml.h"
#include "stdint.h"

#include "CSPrimBox.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimBox::CSPrimBox(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(ID,paraSet,prop)
{
	Type=BOX;
	m_Coords[0].SetParameterSet(paraSet);
	m_Coords[1].SetParameterSet(paraSet);
	PrimTypeName = std::string("Box");
}

CSPrimBox::CSPrimBox(CSPrimBox* primBox, CSProperties *prop) : CSPrimitives(primBox,prop)
{
	Type=BOX;
	m_Coords[0].Copy(&primBox->m_Coords[0]);
	m_Coords[1].Copy(&primBox->m_Coords[1]);
	PrimTypeName = std::string("Box");
}

CSPrimBox::CSPrimBox(ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(paraSet,prop)
{
	Type=BOX;
	m_Coords[0].SetParameterSet(paraSet);
	m_Coords[1].SetParameterSet(paraSet);
	PrimTypeName = std::string("Box");
}


CSPrimBox::~CSPrimBox()
{
}

void CSPrimBox::SetCoord(int index, double val)
{
	if ((index>=0) && (index<6))
	{
		Invalidate();
		m_Coords[index%2].SetValue(index/2,val);
	}
}

void CSPrimBox::SetCoord(int index, const char* val)
{
	if ((index>=0) && (index<6))
	{
		Invalidate();
		m_Coords[index%2].SetValue(index/2,val);
	}
}

void CSPrimBox::SetCoord(int index, std::string val)
{
	if ((index>=0) && (index<6))
	{
		Invalidate();
		m_Coords[index%2].SetValue(index/2,val);
	}
}

void CSPrimBox::CalcBoundBox()
{
	const double* start = m_Coords[0].GetCoords(m_MeshType);
	const double* stop = m_Coords[1].GetCoords(m_MeshType);

	m_BoundBox_CoordSys = m_MeshType;
	for (int i=0;i<3;++i)
	{
		m_BoundBox[2*i]  = start[i];
		m_BoundBox[2*i+1]= stop[i];
	}
	// the dimension in the coordinates the box is given in, as IsInside() reads them; an angle only
	// counts away from the axis
	CoordinateSystem box_cs = (m_PrimCoordSystem!=UNDEFINED_CS) ? m_PrimCoordSystem : m_MeshType;
	const double* p0 = m_Coords[0].GetCoords(m_PrimCoordSystem);
	const double* p1 = m_Coords[1].GetCoords(m_PrimCoordSystem);
	m_Dimension = 0;
	for (int i=0;i<3;++i)
		if ((p0[i]!=p1[i]) && !((box_cs==CYLINDRICAL) && (i==1) && (std::max(p0[0],p1[0])<=0)))
			++m_Dimension;
	// start and stop stay as given: GetBoundBox() sorts them, unless asked to preserve the orientation
	// if the box is defined in a coordinate system other than the expected one, this BB is invalid
	m_BoundBoxValid = (m_MeshType==m_PrimCoordSystem) || (m_PrimCoordSystem==UNDEFINED_CS);
}

bool CSPrimBox::IsInside(const double* Coord, double tol)
{
	if (Coord==NULL) return false;

	const double* start = m_Coords[0].GetCoords(m_PrimCoordSystem);
	const double* stop  = m_Coords[1].GetCoords(m_PrimCoordSystem);
	double pos[3] = {Coord[0],Coord[1],Coord[2]};

	TransformCoords(pos, true, m_MeshType);
	//transform incoming coordinates into the coorindate system of the primitive
	TransformCoordSystem(pos,pos,m_MeshType,m_PrimCoordSystem);
	tol = LocalTolerance(tol);

	if (m_PrimCoordSystem!=UNDEFINED_CS)
		return CoordInRange(pos, start, stop, m_PrimCoordSystem, tol);
	else
		return CoordInRange(pos, start, stop, m_MeshType, tol);
}


bool CSPrimBox::Update(std::string *ErrStr)
{
	bool bOK=m_Coords[0].Evaluate(ErrStr) && m_Coords[1].Evaluate(ErrStr);
	if (bOK==false && ErrStr!=NULL)
	{
		std::stringstream stream;
		stream << std::endl << "Error in Box (ID: " << uiID << "): ";
		ErrStr->append(stream.str());
	}
	m_Coords[0].SetCoordinateSystem(m_PrimCoordSystem, m_MeshType);
	m_Coords[1].SetCoordinateSystem(m_PrimCoordSystem, m_MeshType);
	//update local bounding box
	CalcBoundBox();
	return bOK;
}

bool CSPrimBox::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimitives::Write2XML(elem,parameterised);

	TiXmlElement P1("P1");
	m_Coords[0].Write2XML(&P1,parameterised);
	elem.InsertEndChild(P1);

	TiXmlElement P2("P2");
	m_Coords[1].Write2XML(&P2,parameterised);
	elem.InsertEndChild(P2);
	return true;
}

bool CSPrimBox::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimitives::ReadFromXML(root)==false) return false;
	if (m_Coords[0].ReadFromXML(root.FirstChildElement("P1")) == false)	return false;
	if (m_Coords[1].ReadFromXML(root.FirstChildElement("P2")) == false)	return false;
	return true;
}

void CSPrimBox::ShowPrimitiveStatus(std::ostream& stream)
{
	CSPrimitives::ShowPrimitiveStatus(stream);
	stream << "  Start: " << m_Coords[0].GetValueString(0) << "," << m_Coords[0].GetValueString(1) << "," << m_Coords[0].GetValueString(2) << std::endl;
	stream << "  Stop : " << m_Coords[1].GetValueString(0) << "," << m_Coords[1].GetValueString(1) << "," << m_Coords[1].GetValueString(2) << std::endl;
}

bool CSPrimBox::AddTriangles(CSTriangles& tri, double tol)
{
	// the coordinates as IsInside() reads them
	const double* start = m_Coords[0].GetCoords(m_PrimCoordSystem);
	const double* stop  = m_Coords[1].GetCoords(m_PrimCoordSystem);
	CoordinateSystem cs = (m_PrimCoordSystem!=UNDEFINED_CS) ? m_PrimCoordSystem : m_MeshType;
	int dim = (cs==CYLINDRICAL) ? tri.AddCylindricalBox(start, stop, tol) : tri.AddBox(start, stop);
	return dim>=2;
}
