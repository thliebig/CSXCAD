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
#include <algorithm>
#include "tinyxml.h"
#include "stdint.h"
#define _USE_MATH_DEFINES
#include <math.h>

#include "CSPrimRotPoly.h"
#include "CSTriangles.h"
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
	// the angles as IsInside() takes them, which Update() keeps before it stores the box
	double a0 = m_StartStopAng[0], a1 = m_StartStopAng[1];
	// a profile point at angle t is u e_a + v (cos(t) e_d + sin(t) sk e_k): the extremes along d and k
	// are at vmin or vmax, at the start and stop angle or at a multiple of pi/2 between them
	std::vector<double> angles;
	if (CSTriangles::FullTurn(a1-a0))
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

namespace
{
// the ring u, v clipped to the side s*v>=0 of the line v=0 (Sutherland-Hodgman): on that side it winds
// round a point as often as the ring, on the other not at all; along v=0 it may double back
void ClipRing(const std::vector<double>& u, const std::vector<double>& v, double s,
              std::vector<double>& cu, std::vector<double>& cv)
{
	size_t n = u.size();
	for (size_t i=0;i<n;++i)
	{
		size_t k = (i+1)%n;
		if (s*v[i]>=0)
		{
			cu.push_back(u[i]);
			cv.push_back(v[i]);
		}
		if ((std::min(v[i], v[k])<0) && (std::max(v[i], v[k])>0))
		{
			cu.push_back(u[i] + (u[k]-u[i])*v[i]/(v[i]-v[k]));
			cv.push_back(0);
		}
	}
}
}

bool CSPrimRotPoly::AddGeometry(CSTriangles& tri, double tol)
{
	int a = m_RotAxisDir;
	if ((a<0) || (a>2) || (a==m_NormDir))
		return false;
	int d = 3-a-m_NormDir;        // the radial direction of the profile at angle 0
	// the profile: ru along the axis, rv along d
	std::vector<double> ru, rv;
	Ring(ru, rv);
	if (a!=(m_NormDir+1)%3)
		ru.swap(rv);

	// the angles as Update() keeps them for IsInside()
	double a0 = m_StartStopAng[0], a1 = m_StartStopAng[1], da = a1-a0;
	bool full = CSTriangles::FullTurn(da);
	if (full)
		da = 2*M_PI;
	if (da<0)
		return false;
	double vmax = 0;
	for (double v : rv)
		vmax = std::max(vmax, std::fabs(v));

	// angle 0 is the direction d, turning towards e_x = e_a x e_d (cf. IsInside())
	double ea[3] = {0, 0, 0}, ed[3] = {0, 0, 0}, ex[3];
	ea[a] = 1;
	ed[d] = 1;
	ex[0] = ea[1]*ed[2]-ea[2]*ed[1];
	ex[1] = ea[2]*ed[0]-ea[0]*ed[2];
	ex[2] = ea[0]*ed[1]-ea[1]*ed[0];

	if (GetDimension()<2)
	{
		// no surface: a segment of the profile at the start angle (no angle, or a piece of the axis), or a
		// single point of it turned about the axis
		if (ru.empty())
			return false;
		size_t i0 = 0, i1 = 0;
		if (PointsDimension()==1)
			LineEnds(ru, rv, i0, i1);
		std::vector<double> line;
		auto add = [&](size_t i, double t) {
			for (int m=0;m<3;++m)
				line.push_back(ru[i]*ea[m] + rv[i]*(cos(t)*ed[m] + sin(t)*ex[m]));
		};
		if (i0!=i1)
		{
			add(i0, a0);
			add(i1, a0);
		}
		else
		{
			unsigned int ns = ((da>0) && (rv[i0]!=0)) ? CSTriangles::ArcSegments(da, std::fabs(rv[i0]), tol) : 0;
			add(i0, a0);
			for (unsigned int j=1;j<=ns;++j)
				add(i0, a0 + da*((full && (j==ns)) ? 0 : j)/ns);
		}
		tri.AddPath(line);
		return false;
	}

	size_t t0 = tri.GetNumTriangles();
	// a profile point with v<0 lies on the other side of the axis (as IsInside() has it), where the sweep
	// turns inside out: the profile on each side of the axis is a body of its own, which meets the other
	// at the axis and overlaps it after a full turn. A profile on a line is a sheet: the closed path covers
	// the segment between the two points furthest apart.
	bool line = (PointsDimension()==1);
	// a line square to the axis and across it, turned by more than half a turn: both sides cover the
	// middle, so the shorter one turns only where the longer one does not reach (a sheet covers it once)
	double shorter = 0;
	if (line && (da>M_PI))
	{
		size_t i0, i1;
		LineEnds(ru, rv, i0, i1);
		if ((rv[i0]*rv[i1]<0) && (std::fabs(ru[i1]-ru[i0])<=1e-12*std::fabs(rv[i1]-rv[i0])))
			shorter = (std::fabs(rv[i0])<std::fabs(rv[i1])) ? rv[i0] : rv[i1];
	}
	for (double side : {1.0, -1.0})
	{
		// the angles of this side; no angle: the profile once, at the start angle
		double b0 = a0, db = da;
		if (side*shorter>0)
		{
			b0 = a1-M_PI;
			db = 2*M_PI-da;
			if (db<=0)
				continue;
		}
		bool sfull = full && (side*shorter<=0);
		if (sfull)
			b0 = 0;      // see CSTriangles::ArcSegments()
		unsigned int ns = (db>0) ? CSTriangles::ArcSegments(db, vmax, tol) : 0;
		size_t nang = sfull ? ns : ns+1;
		// what IsInside() counts as inside of the profile on this side: the loops around it are turned,
		// its triangles close it at the start and the stop angle; of a line, its segment is turned
		std::vector<double> pu, pv;
		ClipRing(ru, rv, side, pu, pv);
		std::vector<std::vector<size_t>> loops;
		std::vector<size_t> tris;
		if (line)
		{
			size_t i0, i1;
			// nothing on this side, or a piece of the axis
			if (!LineEnds(pu, pv, i0, i1) || ((pv[i0]==0) && (pv[i1]==0)))
				continue;
			loops.push_back({i0, i1});
		}
		else
		{
			std::vector<double> pw(pu.size(), 0);
			if (!CSTriangles::PolygonRegion(pu, pv, pw, loops, tris, PrimTypeName + " (ID: " + std::to_string(uiID) + ")"))
				continue;
		}
		size_t np = pu.size(), t1 = tri.GetNumTriangles();
		std::vector<unsigned int> idx(np*nang, 0);
		std::vector<bool> used(np, false);
		for (const std::vector<size_t>& L : loops)
			for (size_t i : L)
				used[i] = true;
		for (size_t i=0;i<np;++i)
		{
			if (!used[i])
				continue;
			unsigned int on_axis = (pv[i]==0) ? tri.AddVertex(pu[i]*ea[0], pu[i]*ea[1], pu[i]*ea[2]) : 0;
			for (size_t j=0;j<nang;++j)
			{
				if (pv[i]==0)
				{
					idx[i*nang+j] = on_axis;
					continue;
				}
				double t = (ns>0) ? b0 + db*j/ns : b0, c = cos(t), s = sin(t);
				double p[3];
				for (int m=0;m<3;++m)
					p[m] = pu[i]*ea[m] + pv[i]*(c*ed[m] + s*ex[m]);
				idx[i*nang+j] = tri.AddVertex(p);
			}
		}
		if (ns==0)
		{
			// a sheet: the polygon turned to the start angle, its normals along m_NormDir at angle 0;
			// counter-clockwise in u, v they point along e_x
			for (size_t k=0;k<tris.size();k+=3)
				tri.AddTriangle(idx[tris[k]], idx[tris[k+1]], idx[tris[k+2]]);
			if (ex[m_NormDir]<0)
				tri.Flip(t1);
			continue;
		}
		for (const std::vector<size_t>& L : loops)
		{
			std::vector<unsigned int> grid(L.size()*nang);
			for (size_t k=0;k<L.size();++k)
				for (size_t j=0;j<nang;++j)
					grid[k*nang+j] = idx[L[k]*nang+j];
			tri.AddGrid(grid, L.size(), nang, !line, sfull);   // a line's segment once, not there and back
		}
		if (!sfull)
		{
			// the profile at the start and the stop angle, reversed at the start: so the ends turn the same
			// way round as the walls
			size_t j = nang-1;
			for (size_t k=0;k<tris.size();k+=3)
			{
				tri.AddTriangle(idx[tris[k]*nang], idx[tris[k+2]*nang], idx[tris[k+1]*nang]);
				tri.AddTriangle(idx[tris[k]*nang+j], idx[tris[k+1]*nang+j], idx[tris[k+2]*nang+j]);
			}
		}
		// consistent as built: the loops run around the outline one way and around a hole the other, so a
		// hole's wall faces the hole, also as a closed surface of its own after a full turn; the axes, the
		// direction of the sweep and the side of the axis decide only the sign
		if (!line && (tri.Volume(t1)<0))
			tri.Flip(t1);
	}
	return tri.GetNumTriangles()>t0;
}
