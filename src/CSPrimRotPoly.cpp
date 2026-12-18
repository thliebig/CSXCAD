/*
*	Copyright (C) 2008-2025 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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
#define _USE_MATH_DEFINES
#include <math.h>

#include "CSPrimRotPoly.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimRotPoly::CSPrimRotPoly(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimPolygon(ID,paraSet,prop)
{
	Type=ROTPOLY;
	m_RotAxisDir=0;
	StartStopAngle[0].SetParameterSet(paraSet);
	StartStopAngle[1].SetParameterSet(paraSet);
	StartStopAngle[1].SetValue(2*M_PI); // by default rot poly full rotation
	PrimTypeName = std::string("RotPoly");
}

CSPrimRotPoly::CSPrimRotPoly(CSPrimRotPoly* primRotPoly, CSProperties *prop) : CSPrimPolygon(primRotPoly,prop)
{
	Type=ROTPOLY;
	m_RotAxisDir=primRotPoly->m_RotAxisDir;
	StartStopAngle[0].Copy(&primRotPoly->StartStopAngle[0]);
	StartStopAngle[1].Copy(&primRotPoly->StartStopAngle[1]);
	PrimTypeName = std::string("RotPoly");
}

CSPrimRotPoly::CSPrimRotPoly(ParameterSet* paraSet, CSProperties* prop) : CSPrimPolygon(paraSet,prop)
{
	Type=ROTPOLY;
	m_RotAxisDir=0;
	StartStopAngle[0].SetParameterSet(paraSet);
	StartStopAngle[1].SetParameterSet(paraSet);
	StartStopAngle[1].SetValue(2*M_PI); // by default rot poly full rotation
	PrimTypeName = std::string("RotPoly");
}

CSPrimRotPoly::~CSPrimRotPoly()
{
}

void CSPrimRotPoly::CalcBoundBox()
{
	m_BoundBox_CoordSys = CARTESIAN;
	for (int n=0;n<6;++n)
		m_BoundBox[n] = 0;
	m_Dimension = PointsDimension();
	// padded below: it holds the body, but its sides are not the body's
	m_BoundBoxValid = false;
	int a = m_RotAxisDir;
	size_t np = vCoords.size()/2;
	if ((np==0) || (a<0) || (a>2) || (a==m_NormDir))
		return;
	int d = 3-a-m_NormDir;        // the radial direction of the profile at angle 0
	int k = m_NormDir;            // the direction at angle pi/2: e_a x e_d = sk e_k
	double sk = (d==(a+1)%3) ? 1 : -1;

	// the profile: u along the axis, v along d
	double umin=0, umax=0, vmin=0, vmax=0;
	for (size_t i=0;i<np;++i)
	{
		double p[3] = {0, 0, 0};
		p[(m_NormDir+1)%3] = vCoords[2*i].GetValue();
		p[(m_NormDir+2)%3] = vCoords[2*i+1].GetValue();
		umin = (i==0) ? p[a] : std::min(umin, p[a]);
		umax = (i==0) ? p[a] : std::max(umax, p[a]);
		vmin = (i==0) ? p[d] : std::min(vmin, p[d]);
		vmax = (i==0) ? p[d] : std::max(vmax, p[d]);
	}
	// the angles as IsInside() takes them
	double a0 = StartStopAngle[0].GetValue(), a1 = StartStopAngle[1].GetValue();
	if (a0>a1)
		a1 += 2*M_PI;
	// a profile point at angle t is u e_a + v (cos(t) e_d + sin(t) sk e_k): the extremes along d and k
	// are at vmin or vmax, at the start and stop angle or at a multiple of pi/2 between them
	std::vector<double> angles;
	if (a1-a0>=2*M_PI*(1-1e-12))
		angles = {0, M_PI/2, M_PI, 3*M_PI/2};
	else
	{
		angles = {a0, a1};
		for (double q=ceil(a0/(M_PI/2)); q*M_PI/2<a1; q+=1)
			angles.push_back(q*M_PI/2);
	}
	m_BoundBox[2*a] = umin;
	m_BoundBox[2*a+1] = umax;
	bool first = true;
	for (double t : angles)
		for (double v : {vmin, vmax})
		{
			double cd = v*cos(t), ck = sk*v*sin(t);
			m_BoundBox[2*d] = first ? cd : std::min(m_BoundBox[2*d], cd);
			m_BoundBox[2*d+1] = first ? cd : std::max(m_BoundBox[2*d+1], cd);
			m_BoundBox[2*k] = first ? ck : std::min(m_BoundBox[2*k], ck);
			m_BoundBox[2*k+1] = first ? ck : std::max(m_BoundBox[2*k+1], ck);
			first = false;
		}
	// cos and sin are rounded (cos(pi/2) is not 0): a little more than that, so that the box holds the
	// surface at the start and stop angle exactly
	double pad = 1e-12*std::max(std::fabs(vmin), std::fabs(vmax));
	for (int n : {d, k})
	{
		m_BoundBox[2*n] -= pad;
		m_BoundBox[2*n+1] += pad;
	}
	// sweeping adds a dimension, unless there is no angle or the profile lies on the axis
	if ((a1>a0) && ((vmin!=0) || (vmax!=0)))
		m_Dimension = std::min(m_Dimension+1, 3);
}

bool CSPrimRotPoly::IsInside(const double* inCoord, double tol)
{
	if (inCoord==NULL) return false;
	// a setter invalidated the bounding box used below, or Update() was never called
	if (m_Dimension<0)
		this->Update();

	double Coord[3];
	//transform incoming coordinates into cartesian coords
	TransformCoordSystem(inCoord,Coord,m_MeshType,CARTESIAN);
	if (m_Transform && Type==ROTPOLY)
	{
		TransformCoords(Coord,true, CARTESIAN);
		tol = LocalTolerance(tol);
	}
	// outside the box of the body
	for (int n=0;n<3;++n)
		if ((m_BoundBox[2*n]-tol>Coord[n]) || (m_BoundBox[2*n+1]+tol<Coord[n]))
			return false;

	double origin[3]={0,0,0};
	double dir[3]={0,0,0};
	dir[m_RotAxisDir] = 1;
	double foot;
	double dist;
	Point_Line_Distance(Coord, origin, dir, foot, dist);

	int raP = (m_RotAxisDir+1)%3;
	int raPP = (m_RotAxisDir+2)%3;
	double alpha = atan2(Coord[raPP],Coord[raP]);
	if (raP == m_NormDir)
		alpha=alpha-M_PI/2;
	if (alpha<0)
		alpha+=2*M_PI;
	// the angle the tolerance covers at this distance from the axis; close to it any angle
	double dalpha = (dist>tol) ? tol/dist : 2*M_PI;

	origin[0] = dist;origin[1] = dist;origin[2] = dist;
	origin[m_NormDir] = 0;
	origin[m_RotAxisDir] = foot;

	// the angle within the start and stop angle, give or take dalpha
	double lo = m_StartStopAng[0]-dalpha;
	auto in_range = [&](double a)
	{
		while (a<lo)
			a+=2*M_PI;
		while (a>=lo+2*M_PI)
			a-=2*M_PI;
		return a<=m_StartStopAng[1]+dalpha;
	};

	// the point turned into the profile plane, at angle 0
	int nP = (m_NormDir+1)%3, nPP = (m_NormDir+2)%3;
	if (in_range(alpha) && IsInsidePolygon(origin[nP], origin[nPP], tol))
		return true;

	// the half plane on the other side of the axis
	dist*=-1;
	if (!in_range(alpha+M_PI))
		return false;

	origin[0] = dist;origin[1] = dist;origin[2] = dist;
	origin[m_NormDir] = 0;
	origin[m_RotAxisDir] = foot;
	return IsInsidePolygon(origin[nP], origin[nPP], tol);
}


bool CSPrimRotPoly::Update(std::string *ErrStr)
{
	int EC=0;
	bool bOK=true;

	EC=StartStopAngle[0].Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		bOK=false;
		std::stringstream stream;
		stream << std::endl << "Error in RotPoly Start Angle (ID: " << uiID << "): ";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}

	EC=StartStopAngle[1].Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		bOK=false;
		std::stringstream stream;
		stream << std::endl << "Error in RotPoly Stop Angle (ID: " << uiID << "): ";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}

	// make angle range to 0..2*M_PI & stop > start!
	m_StartStopAng[0]=StartStopAngle[0].GetValue();
	m_StartStopAng[1]=StartStopAngle[1].GetValue();
	if (m_StartStopAng[0]>m_StartStopAng[1])
		m_StartStopAng[1]+=2*M_PI;
	if (m_StartStopAng[0]>2*M_PI)
	{
		m_StartStopAng[0]-=2*M_PI;
		m_StartStopAng[1]-=2*M_PI;
	}
	if (m_StartStopAng[0]<0)
	{
		m_StartStopAng[0]+=2*M_PI;
		m_StartStopAng[1]+=2*M_PI;
	}

	// last, as it stores the bounding box, which needs the angles too
	if (!CSPrimPolygon::Update(ErrStr))
		bOK=false;

	return bOK;
}

bool CSPrimRotPoly::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimPolygon::Write2XML(elem,parameterised);

	elem.SetAttribute("RotAxisDir",m_RotAxisDir);

	TiXmlElement Ang("Angles");
	WriteTerm(StartStopAngle[0],Ang,"Start",parameterised);
	WriteTerm(StartStopAngle[1],Ang,"Stop",parameterised);
	elem.InsertEndChild(Ang);
	return true;
}

bool CSPrimRotPoly::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimPolygon::ReadFromXML(root)==false) return false;

	if (Elevation.GetValue()!=0)
		std::cerr << __func__ << ": Warning: An elevation for a rotational poly is not supported! Skipping!" << std::endl;
	Elevation.SetValue(0);

	TiXmlElement *elem = root.ToElement();
	if (elem==NULL) return false;

	int help;
	if (elem->QueryIntAttribute("RotAxisDir",&help)!=TIXML_SUCCESS)
		 return false;
	m_RotAxisDir=help;

	TiXmlElement *NV=elem->FirstChildElement("Angles");
	if (NV==NULL) return false;
	if (ReadTerm(StartStopAngle[0],*NV,"Start")==false) return false;
	if (ReadTerm(StartStopAngle[1],*NV,"Stop")==false) return false;

	return true;
}
