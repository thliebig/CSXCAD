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
#include <cmath>
#include "tinyxml.h"
#include "stdint.h"

#include "CSPrimPolygon.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimPolygon::CSPrimPolygon(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(ID,paraSet,prop)
{
	Type=POLYGON;
	m_NormDir = 0;
	Elevation.SetParameterSet(paraSet);
	PrimTypeName = std::string("Polygon");
}

CSPrimPolygon::CSPrimPolygon(CSPrimPolygon* primPolygon, CSProperties *prop) : CSPrimitives(primPolygon,prop)
{
	Type=POLYGON;
	m_NormDir = primPolygon->m_NormDir;
	Elevation.Copy(&primPolygon->Elevation);
	for (size_t i=0;i<primPolygon->vCoords.size();++i)
		vCoords.push_back(primPolygon->vCoords.at(i));
	PrimTypeName = std::string("Polygon");
}

CSPrimPolygon::CSPrimPolygon(ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(paraSet,prop)
{
	Type=POLYGON;
	m_NormDir = 0;
	Elevation.SetParameterSet(paraSet);
	PrimTypeName = std::string("Polygon");
}

CSPrimPolygon::~CSPrimPolygon()
{
}

CSPrimPolygon* CSPrimPolygon::GetCopy(CSProperties *prop) {return new CSPrimPolygon(this,prop);}

void CSPrimPolygon::SetCoord(int index, double val)
{
	Invalidate();
	if ((index>=0) && (index<(int)vCoords.size())) vCoords.at(index).SetValue(val);
}

void CSPrimPolygon::SetCoord(int index, const std::string val)
{
	Invalidate();
	if ((index>=0) && (index<(int)vCoords.size())) vCoords.at(index).SetValue(val);
}

void CSPrimPolygon::AddCoord(double val)
{
	Invalidate();
	vCoords.push_back(ParameterScalar(clParaSet,val));
}

void CSPrimPolygon::AddCoord(const std::string val)
{
	Invalidate();
	vCoords.push_back(ParameterScalar(clParaSet,val));
}

void CSPrimPolygon::RemoveCoords(int /*index*/)
{
	//not yet implemented
}

double CSPrimPolygon::GetCoord(int index)
{
	if ((index>=0) && (index<(int)vCoords.size())) return vCoords.at(index).GetValue();
	return 0;
}

ParameterScalar* CSPrimPolygon::GetCoordPS(int index)
{
	if ((index>=0) && (index<(int)vCoords.size())) return &vCoords.at(index);
	return NULL;
}

size_t CSPrimPolygon::GetQtyCoords() {return vCoords.size()/2;}

double* CSPrimPolygon::GetAllCoords(size_t &Qty, double* array)
{
	Qty=vCoords.size();
	delete[] array;
	array = new double[Qty];
	for (size_t i=0;i<Qty;++i) array[i]=vCoords.at(i).GetValue();
	return array;
}

void CSPrimPolygon::SetNormDir(int dir)
{
	Invalidate();
	if ((dir>=0) && (dir<3))
		m_NormDir=dir;
}

int CSPrimPolygon::PointsDimension() const
{
	std::vector<double> u, v;
	Ring(u, v);
	size_t i0, i1;
	if (!LineEnds(u, v, i0, i1))
		return 0;
	// as CSTriangles::PolygonRegion() takes them: points closer than 1e-12 of the size (more far from the
	// origin, where the coordinates are rounded coarser) are one, and a point that close to a line is on it
	double du = u[i1]-u[i0], dv = v[i1]-v[i0], len = std::hypot(du, dv);
	double big = 0;
	for (size_t i=0;i<u.size();++i)
		big = std::max(big, std::max(std::fabs(u[i]), std::fabs(v[i])));
	double eps = std::max(1e-12*len, 64*std::numeric_limits<double>::epsilon()*big);
	if (len<=eps)
		return 0;
	for (size_t i=0;i<u.size();++i)
		if (std::fabs(du*(v[i]-v[i0]) - dv*(u[i]-u[i0]))>eps*len)
			return 2;
	return 1;
}

void CSPrimPolygon::Ring(std::vector<double>& u, std::vector<double>& v) const
{
	size_t np = vCoords.size()/2;
	u.resize(np);
	v.resize(np);
	for (size_t i=0;i<np;++i)
	{
		u[i] = vCoords[2*i].GetValue();
		v[i] = vCoords[2*i+1].GetValue();
	}
}

bool CSPrimPolygon::LineEnds(const std::vector<double>& u, const std::vector<double>& v, size_t& i0, size_t& i1)
{
	// the point furthest from the first one is an end, the point furthest from that end the other one
	auto furthest = [&](size_t a) {
		size_t f = a;
		double dmax = 0;
		for (size_t i=0;i<u.size();++i)
		{
			double d = (u[i]-u[a])*(u[i]-u[a]) + (v[i]-v[a])*(v[i]-v[a]);
			if (d>dmax)
			{
				dmax = d;
				f = i;
			}
		}
		return f;
	};
	if (u.empty())
		return false;
	i0 = furthest(0);
	i1 = furthest(i0);
	return i1!=i0;
}

void CSPrimPolygon::CalcBoundBox()
{
	m_BoundBox_CoordSys = CARTESIAN;
	m_Dimension = PointsDimension();
	m_BoundBoxValid = false;
	if (vCoords.size()<2)
	{
		for (int i=0;i<6;++i) m_BoundBox[i]=0;
		return;
	}
	double xmin = vCoords.at(0).GetValue(), xmax = vCoords.at(0).GetValue();
	double ymin = vCoords.at(1).GetValue(), ymax = vCoords.at(1).GetValue();
	for (size_t i=1;i<vCoords.size()/2;++i)
	{
		double x = vCoords.at(2*i).GetValue();
		double y = vCoords.at(2*i+1).GetValue();
		if (x<xmin) xmin=x;
		else if (x>xmax) xmax=x;
		if (y<ymin) ymin=y;
		else if (y>ymax) ymax=y;
	}
	int nP = (m_NormDir+1)%3;
	int nPP = (m_NormDir+2)%3;
	m_BoundBox[2*m_NormDir] = m_BoundBox[2*m_NormDir+1] = Elevation.GetValue();
	m_BoundBox[2*nP] = xmin;
	m_BoundBox[2*nP+1] = xmax;
	m_BoundBox[2*nPP] = ymin;
	m_BoundBox[2*nPP+1] = ymax;
	// the box of the vertices (and of a linear polygon's extrusion) holds the polygon, as long as it is not
	// transformed and both it and the mesh are Cartesian
	m_BoundBoxValid = !HasTransform() && (m_MeshType==CARTESIAN)
		&& ((m_PrimCoordSystem==CARTESIAN) || (m_PrimCoordSystem==UNDEFINED_CS));
}

bool CSPrimPolygon::IsInside(const double* inCoord, double tol)
{
	if (inCoord==NULL) return false;
	// a setter invalidated the bounding box used below, or Update() was never called
	if (m_Dimension<0)
		this->Update();
	if (vCoords.size()<2) return false;

	double Coord[3];
	//transform incoming coordinates into cartesian coords
	TransformCoordSystem(inCoord,Coord,m_MeshType,CARTESIAN);
	if (m_Transform && Type==POLYGON)
	{
		TransformCoords(Coord,true, CARTESIAN);
		tol = LocalTolerance(tol);
	}

	for (unsigned int n=0;n<3;++n)
		if ((m_BoundBox[2*n]-tol>Coord[n]) || (m_BoundBox[2*n+1]+tol<Coord[n])) return false;

	return IsInsidePolygon(Coord[(m_NormDir+1)%3], Coord[(m_NormDir+2)%3], tol);
}

// put each edge into all strips it passes through
void CSPrimPolygon::SortEdges()
{
	m_Strips.clear();
	std::vector<double> u, v;
	Ring(u, v);
	size_t np = v.size();
	if (np==0) return;
	auto range = std::minmax_element(v.begin(), v.end());
	m_StripStart = *range.first;
	double height = *range.second - m_StripStart, sum = 0;
	for (size_t i=0;i<np;++i)
		sum += std::fabs(v[i]-v[(i+1)%np]);
	// a line across the polygon meets sum/height edges on average, a strip about three times as many;
	// an edge is in 1.5 strips on average, however long the edges are; a polygon without a height (0/0) has one
	m_Strips.resize((size_t)std::max(1.0, np*(height/sum)/2));
	m_StripsPerLength = std::min(m_Strips.size()/height, std::numeric_limits<double>::max());
	for (size_t i=0;i<np;++i)
	{
		size_t prev = i ? i-1 : np-1;
		for (size_t n=GetStrip(std::min(v[prev], v[i]));n<=GetStrip(std::max(v[prev], v[i]));++n)
			m_Strips[n].push_back({u[prev], v[prev], u[i], v[i]});
	}
}

// the first and the last strip also hold everything below and above the polygon
size_t CSPrimPolygon::GetStrip(double y) const
{
	return (size_t)std::max(0.0, std::min((y-m_StripStart)*m_StripsPerLength, m_Strips.size()-1.0));
}

bool CSPrimPolygon::IsInsidePolygon(double x, double y, double tol) const
{
	if (vCoords.size()<2) return false;
	int wn = 0;

	for (const auto& [x1, y1, x2, y2] : m_Strips[GetStrip(y)])
	{
		//check if coord is on a cartesian edge exactly
		if ((x2==x1) && (x1==x) && ( ((y<y1) && (y>y2)) || ((y>y1) && (y<y2)) ))
			return true;
		if ((y2==y1) && (y1==y) && ( ((x<x1) && (x>x2)) || ((x>x1) && (x<x2)) ))
			return true;

		bool startover = y1 >= y;
		bool endover = y2 >= y;
		if (startover != endover)
		{
			if ((y2 - y)*(x2 - x1) <= (y2 - y1)*(x2 - x))
			{
				if (endover) wn ++;
			}
			else
			{
				if (!endover) wn --;
			}
		}
	}
	// return true if polygon is inside the polygon
	if (wn != 0)
		return true;

	// or on an edge or corner, or within the tolerance of it
	size_t last = GetStrip(y+tol);
	for (size_t n=GetStrip(y-tol);n<=last;++n)
		for (const auto& [x1, y1, x2, y2] : m_Strips[n])
		{
			double dx = x2-x1, dy = y2-y1;
			double len2 = dx*dx+dy*dy;
			double t = len2>0 ? ((x-x1)*dx+(y-y1)*dy)/len2 : 0;
			t = std::max(0.0, std::min(1.0, t));
			double ex = x1+t*dx-x, ey = y1+t*dy-y;
			if (ex*ex+ey*ey<=tol*tol)
				return true;
		}
	return false;
}


bool CSPrimPolygon::Update(std::string *ErrStr)
{
	int EC=0;
	bool bOK=true;
	if (! ((m_PrimCoordSystem==CARTESIAN) || (m_PrimCoordSystem==UNDEFINED_CS && m_MeshType==CARTESIAN)))
	{
		std::cerr << "CSPrimPolygon::Update: Warning: CSPrimPolygon can not be defined in non Cartesian coordinate systems! Result may be unexpected..." << std::endl;
		if (ErrStr!=NULL)
			ErrStr->append("Warning: CSPrimPolygon can not be defined in non Cartesian coordinate systems! Result may be unexpected...\n");
	}
	for (size_t i=0;i<vCoords.size();++i)
	{
		EC=vCoords[i].Evaluate();
		if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
		if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
		{
			bOK=false;
			std::stringstream stream;
			stream << std::endl << "Error in Polygon (ID: " << uiID << "): ";
			ErrStr->append(stream.str());
			PSErrorCode2Msg(EC,ErrStr);
		}
	}

	EC=Elevation.Evaluate();
	if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
	if ((EC!=ParameterScalar::PS_NO_ERROR)  && (ErrStr!=NULL))
	{
		bOK=false;
		std::stringstream stream;
		stream << std::endl << "Error in Polygon Elevation (ID: " << uiID << "): ";
		ErrStr->append(stream.str());
		PSErrorCode2Msg(EC,ErrStr);
	}

	//update local bounding box and strips used to speedup IsInside()
	CalcBoundBox();
	SortEdges();

	return bOK;
}

bool CSPrimPolygon::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimitives::Write2XML(elem,parameterised);

	WriteTerm(Elevation,elem,"Elevation",parameterised);

	elem.SetAttribute("NormDir",m_NormDir);

	elem.SetAttribute("QtyVertices",(int)vCoords.size()/2);

	for (size_t i=0;i<vCoords.size()/2;++i)
	{
		TiXmlElement VT("Vertex");
		WriteTerm(vCoords.at(i*2),VT,"X1",parameterised);
		WriteTerm(vCoords.at(i*2+1),VT,"X2",parameterised);
		elem.InsertEndChild(VT);
	}
	return true;
}

bool CSPrimPolygon::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimitives::ReadFromXML(root)==false) return false;

	TiXmlElement *elem = root.ToElement();
	if (elem==NULL) return false;
	if (ReadTerm(Elevation,*elem,"Elevation")==false)
		Elevation.SetValue(0);

	int help;
	if (elem->QueryIntAttribute("NormDir",&help)!=TIXML_SUCCESS)
		 return false;
	m_NormDir=help;

	TiXmlElement *VT=root.FirstChildElement("Vertex");
	if (vCoords.size()!=0) return false;
	int i=0;
	while (VT)
	{
		for (int n=0;n<2;++n) this->AddCoord(0.0);

		if (ReadTerm(vCoords.at(i*2),*VT,"X1")==false) return false;
		if (ReadTerm(vCoords.at(i*2+1),*VT,"X2")==false) return false;

		VT=VT->NextSiblingElement("Vertex");
		++i;
	};

	return true;
}

bool CSPrimPolygon::Region(std::vector<double>& u, std::vector<double>& v, std::vector<std::vector<size_t>>& loops,
                           std::vector<size_t>& tris) const
{
	Ring(u, v);
	std::vector<double> w(u.size(), 0);
	return CSTriangles::PolygonRegion(u, v, w, loops, tris, PrimTypeName + " (ID: " + std::to_string(uiID) + ")");
}

bool CSPrimPolygon::AddGeometry(CSTriangles& tri, double tol)
{
	UNUSED(tol);
	std::vector<double> u, v;
	const int dim = PointsDimension();
	if (dim<2)
	{
		// points on a line: the segment between the two furthest apart; else a single point
		Ring(u, v);
		if (u.empty())
			return false;
		size_t i0 = 0, i1 = 0;
		if (dim==1)
			LineEnds(u, v, i0, i1);
		std::vector<double> line;
		for (size_t i : {i0, i1})
		{
			double p[3];
			p[m_NormDir] = Elevation.GetValue();
			p[(m_NormDir+1)%3] = u[i];
			p[(m_NormDir+2)%3] = v[i];
			line.insert(line.end(), p, p+3);
		}
		tri.AddPath(line);
		return false;
	}
	std::vector<std::vector<size_t>> loops;
	std::vector<size_t> tris;
	if (!Region(u, v, loops, tris))
		return false;
	// counter-clockwise in the plane: the normals along +m_NormDir
	std::vector<unsigned int> vid(u.size(), 0);
	std::vector<bool> has(u.size(), false);
	for (size_t i : tris)
		if (!has[i])
		{
			double p[3];
			p[m_NormDir] = Elevation.GetValue();
			p[(m_NormDir+1)%3] = u[i];
			p[(m_NormDir+2)%3] = v[i];
			vid[i] = tri.AddVertex(p);
			has[i] = true;
		}
	for (size_t t=0; t<tris.size(); t+=3)
		tri.AddTriangle(vid[tris[t]], vid[tris[t+1]], vid[tris[t+2]]);
	return true;
}
