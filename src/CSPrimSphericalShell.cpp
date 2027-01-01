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

#include "CSPrimSphericalShell.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimSphericalShell::CSPrimSphericalShell(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimSphere(ID,paraSet,prop)
{
	Type=SPHERICALSHELL;
	PrimTypeName = std::string("SphericalShell");
	psShellWidth.SetParameterSet(paraSet);
}

CSPrimSphericalShell::CSPrimSphericalShell(CSPrimSphericalShell* sphere, CSProperties *prop) : CSPrimSphere(sphere,prop)
{
	Type=SPHERICALSHELL;
	PrimTypeName = std::string("SphericalShell");
	psShellWidth.Copy(&sphere->psShellWidth);
}

CSPrimSphericalShell::CSPrimSphericalShell(ParameterSet* paraSet, CSProperties* prop) : CSPrimSphere(paraSet,prop)
{
	Type=SPHERICALSHELL;
	PrimTypeName = std::string("SphericalShell");
	psShellWidth.SetParameterSet(paraSet);
}


CSPrimSphericalShell::~CSPrimSphericalShell()
{
}

void CSPrimSphericalShell::CalcBoundBox()
{
	const double* center = m_Center.GetCartesianCoords();
	m_BoundBox_CoordSys = CARTESIAN;
	double radius = psRadius.GetValue();
	double shellwidth = psShellWidth.GetValue();
	for (unsigned int i=0;i<3;++i)
	{
		m_BoundBox[2*i]=center[i]-radius-shellwidth/2.0;
		m_BoundBox[2*i+1]=center[i]+radius+shellwidth/2.0;
	}
	// without a width only the sphere's surface, also with a width up to 1e-12 of the largest
	// coordinate: rounding loses it, and the two surfaces would fall together
	double big = 0;
	for (int n=0;n<6;++n)
		big = std::max(big, std::fabs(m_BoundBox[n]));
	if (shellwidth>1e-12*big)
		m_Dimension = (radius+shellwidth/2.0>0) ? 3 : 0;
	else
		m_Dimension = (radius>0) ? 2 : 0;
	m_BoundBoxValid = true;
}

bool CSPrimSphericalShell::IsInside(const double* Coord, double tol)
{
	if (Coord==NULL) return false;
	double out[3];
	const double* center = m_Center.GetCartesianCoords();
	TransformCoordSystem(Coord,out,m_MeshType,CARTESIAN);
	if (m_Transform)
		m_Transform->InvertTransform(out,out);
	double dist=sqrt(pow(out[0]-center[0],2)+pow(out[1]-center[1],2)+pow(out[2]-center[2],2));
	if (fabs(dist-psRadius.GetValue())<=psShellWidth.GetValue()/2.0+LocalTolerance(tol))
		return true;
	return false;
}

bool CSPrimSphericalShell::Update(std::string *ErrStr)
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
	if (!CSPrimSphere::Update(ErrStr))
		bOK=false;

	return bOK;
}

bool CSPrimSphericalShell::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimSphere::Write2XML(elem,parameterised);

	WriteTerm(psShellWidth,elem,"ShellWidth",parameterised);
	return true;
}

bool CSPrimSphericalShell::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimSphere::ReadFromXML(root)==false) return false;

	TiXmlElement *elem = root.ToElement();
	if (elem==NULL) return false;
	if (ReadTerm(psShellWidth,*elem,"ShellWidth")==false) return false;

	return true;
}

void CSPrimSphericalShell::ShowPrimitiveStatus(std::ostream& stream)
{
	CSPrimSphere::ShowPrimitiveStatus(stream);
	stream << "  Shell width: " << psShellWidth.GetValueString() << std::endl;
}

bool CSPrimSphericalShell::AddGeometry(CSTriangles& tri, double tol)
{
	const double* centre = m_Center.GetCartesianCoords();
	// without a width (dimension 2) only the sphere at the radius
	double r = psRadius.GetValue(), w = (GetDimension()==3) ? psShellWidth.GetValue() : 0;
	if ((GetDimension()==0) && (r==0))
		tri.AddPath({centre[0], centre[1], centre[2]});
	if (tri.AddSphere(centre, r+w/2, tol)==0)
		return false;
	size_t ti = tri.GetNumTriangles();
	// the tolerance scaled with the radius gives both spheres the same segments: their facets are
	// parallel and never cross, however thin the shell
	if ((w>0) && tri.AddSphere(centre, r-w/2, tol*(r-w/2)/(r+w/2)))
		tri.Flip(ti);   // the inner surface faces the hollow
	return true;
}
