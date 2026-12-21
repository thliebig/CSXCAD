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
#include <algorithm>
#include <cmath>
#include "tinyxml.h"
#include "stdint.h"

#include "CSPrimCylindricalShell.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimCylindricalShell::CSPrimCylindricalShell(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimCylinder(ID,paraSet,prop)
{
	Type=CYLINDRICALSHELL;
	PrimTypeName = std::string("CylindricalShell");
	psShellWidth.SetParameterSet(paraSet);
}

CSPrimCylindricalShell::CSPrimCylindricalShell(CSPrimCylindricalShell* cylinder, CSProperties *prop) : CSPrimCylinder(cylinder,prop)
{
	Type=CYLINDRICALSHELL;
	PrimTypeName = std::string("CylindricalShell");
	psShellWidth.Copy(&cylinder->psShellWidth);
}

CSPrimCylindricalShell::CSPrimCylindricalShell(ParameterSet* paraSet, CSProperties* prop) : CSPrimCylinder(paraSet,prop)
{
	Type=CYLINDRICALSHELL;
	PrimTypeName = std::string("CylindricalShell");
	psShellWidth.SetParameterSet(paraSet);
}

CSPrimCylindricalShell::~CSPrimCylindricalShell()
{
}

void CSPrimCylindricalShell::CalcBoundBox()
{
	CSPrimCylinder::CalcBoundBox();
	// without a width only the wall at the radius, also with a width up to 1e-12 of the largest
	// coordinate: rounding loses it, and the two walls would fall together
	double big = 0;
	for (int n=0;n<6;++n)
		big = std::max(big, std::fabs(m_BoundBox[n]));
	if ((m_Dimension==3) && (psShellWidth.GetValue()<=1e-12*big))
		m_Dimension = 2;
}

bool CSPrimCylindricalShell::IsInside(const double* Coord, double tol)
{
	if (Coord==NULL) return false;
	// a setter invalidated the bounding box used below, or Update() was never called
	if (m_Dimension<0)
		this->Update();
	const double* start=m_AxisCoords[0].GetCartesianCoords();
	const double* stop =m_AxisCoords[1].GetCartesianCoords();
	double pos[3];
	//transform incoming coordinates into cartesian coords
	TransformCoordSystem(Coord,pos,m_MeshType,CARTESIAN);
	if (m_Transform)
		m_Transform->InvertTransform(pos,pos);
	tol = LocalTolerance(tol);

	for (int n=0;n<3;++n)
		if (pos[n]<m_BoundBox[2*n]-tol || pos[n]>m_BoundBox[2*n+1]+tol)
			return false;

	double foot,dist;
	Point_Line_Distance(pos,start,stop,foot,dist);
	double length = sqrt(pow(stop[0]-start[0],2)+pow(stop[1]-start[1],2)+pow(stop[2]-start[2],2));

	// the tolerance along the axis, in parts of its length
	double dfoot = (length>0) ? tol/length : 0;
	if ((foot<-dfoot) || (foot>1+dfoot)) //the foot point is not on the axis
		return false;
	if (fabs(dist-psRadius.GetValue())>psShellWidth.GetValue()/2.0+tol)
		return false;

	return true;
}

bool CSPrimCylindricalShell::Update(std::string *ErrStr)
{
	int EC=0;
	bool bOK=true;

	EC=psShellWidth.Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		bOK=false;
		std::stringstream stream;
		stream << std::endl << "Error in " << PrimTypeName << " shell-width (ID: " << uiID << "): ";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}

	// last, as it stores the bounding box, which needs the width too
	if (!CSPrimCylinder::Update(ErrStr))
		bOK=false;

	return bOK;
}

bool CSPrimCylindricalShell::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimCylinder::Write2XML(elem,parameterised);

	WriteTerm(psShellWidth,elem,"ShellWidth",parameterised);
	return true;
}

bool CSPrimCylindricalShell::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimCylinder::ReadFromXML(root)==false) return false;

	TiXmlElement *elem = root.ToElement();
	if (elem==NULL) return false;
	if (ReadTerm(psShellWidth,*elem,"ShellWidth")==false) return false;
	return true;
}

void CSPrimCylindricalShell::ShowPrimitiveStatus(std::ostream& stream)
{
	CSPrimCylinder::ShowPrimitiveStatus(stream);
	stream << "  Shell width: " << psShellWidth.GetValueString() << std::endl;
}

bool CSPrimCylindricalShell::AddTriangles(CSTriangles& tri, double tol)
{
	// without a width (dimension 2) only the wall at the radius
	double r = psRadius.GetValue(), w = (GetDimension()==3) ? psShellWidth.GetValue() : 0;
	return tri.AddCylinder(m_AxisCoords[0].GetCartesianCoords(), m_AxisCoords[1].GetCartesianCoords(), r-w/2, r+w/2, tol)>0;
}
