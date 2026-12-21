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

#define _USE_MATH_DEFINES
#include <sstream>
#include <iostream>
#include <limits>
#include <algorithm>
#include <cmath>
#include <vector>
#include "tinyxml.h"
#include "stdint.h"

#include "CSPrimMultiBox.h"
#include "CSTriangles.h"
#include "CSProperties.h"
#include "CSUseful.h"

CSPrimMultiBox::CSPrimMultiBox(unsigned int ID, ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(ID,paraSet,prop)
{
	Type=MULTIBOX;
	PrimTypeName = std::string("MultiBox");
}

CSPrimMultiBox::CSPrimMultiBox(CSPrimMultiBox* multiBox, CSProperties *prop) : CSPrimitives(multiBox, prop)
{
	Type=MULTIBOX;
	for (size_t i=0;i<multiBox->vCoords.size();++i)
		vCoords.push_back(new ParameterScalar(multiBox->vCoords.at(i)));
	PrimTypeName = std::string("MultiBox");
}

CSPrimMultiBox::CSPrimMultiBox(ParameterSet* paraSet, CSProperties* prop) : CSPrimitives(paraSet,prop)
{
	Type=MULTIBOX;
	PrimTypeName = std::string("MultiBox");
}

CSPrimMultiBox::~CSPrimMultiBox()
{
	for (size_t i=0; i<vCoords.size(); ++i)
		delete vCoords.at(i);
}

CSPrimitives* CSPrimMultiBox::GetCopy(CSProperties *prop) {return new CSPrimMultiBox(this,prop);}

void CSPrimMultiBox::SetCoord(int index, double val)
{
	Invalidate();
	if ((index>=0) && (index<(int)vCoords.size()))
		vCoords.at(index)->SetValue(val);
}

void CSPrimMultiBox::SetCoord(int index, const char* val)
{
	Invalidate();
	if ((index>=0) && (index<(int)vCoords.size()))
		vCoords.at(index)->SetValue(val);
}

void CSPrimMultiBox::AddCoord(double val)
{
	Invalidate();
	vCoords.push_back(new ParameterScalar(clParaSet,val));
}

void CSPrimMultiBox::AddCoord(const char* val)
{
	Invalidate();
	vCoords.push_back(new ParameterScalar(clParaSet,val));
}

void CSPrimMultiBox::AddBox(int initBox)
{
	Invalidate();
	ClearOverlap();
	if ((initBox<0) || (((initBox+1)*6)>(int)vCoords.size()))
	{
		for (unsigned int i=0;i<6;++i)
			AddCoord(0.0);
	}
	else for (unsigned int i=0;i<6;++i)
		vCoords.push_back(new ParameterScalar(vCoords.at(6*initBox+i)));
}

void CSPrimMultiBox::DeleteBox(size_t box)
{
	Invalidate();
	if ((box+1)*6>vCoords.size()) return;
	std::vector<ParameterScalar*>::iterator start=vCoords.begin()+(box*6);
	std::vector<ParameterScalar*>::iterator end=vCoords.begin()+(box*6+6);

	for (std::vector<ParameterScalar*>::iterator it=start; it!=end; ++it)
		delete *it;
	vCoords.erase(start,end);
}


double CSPrimMultiBox::GetCoord(int index)
{
	if ((index>=0) && (index<(int)vCoords.size()))
		return vCoords.at(index)->GetValue();
	return 0;
}

ParameterScalar* CSPrimMultiBox::GetCoordPS(int index)
{
	if ((index>=0) && (index<(int)vCoords.size()))
		return vCoords.at(index);
	return NULL;
}

double* CSPrimMultiBox::GetAllCoords(size_t &Qty, double* array)
{
	Qty=vCoords.size();
	delete[] array;
	array = new double[Qty];
	for (size_t i=0;i<Qty;++i)
		array[i]=vCoords.at(i)->GetValue();
	return array;
}

void CSPrimMultiBox::ClearOverlap()
{
	if (vCoords.size()%6==0) return;  //no work to be done

	size_t new_size = vCoords.size() - vCoords.size()%6;
	for (size_t i=new_size; i<vCoords.size(); ++i)
		delete vCoords.at(i);
	vCoords.resize(new_size);
}

void CSPrimMultiBox::CalcBoundBox()
{
	for (int n=0;n<6;++n) m_BoundBox[n] = 0;
	// the dimension of the largest box, not of the box around all of them; an angle only counts
	// away from the axis
	m_Dimension = 0;
	for (unsigned int i=0;i<vCoords.size()/6;++i)
	{
		int box_dim = 0;
		bool on_axis = (m_MeshType==CYLINDRICAL) && (std::max(vCoords.at(6*i)->GetValue(), vCoords.at(6*i+1)->GetValue())<=0);
		for (unsigned int n=0;n<3;++n)
			if ((vCoords.at(6*i+2*n)->GetValue()!=vCoords.at(6*i+2*n+1)->GetValue()) && !(on_axis && (n==1)))
				++box_dim;
		m_Dimension = std::max(m_Dimension, box_dim);
	}
	for (unsigned int i=0;i<vCoords.size()/6;++i)
	{
		for (unsigned int n=0;n<3;++n)
		{
			if (vCoords.at(6*i+2*n)->GetValue()<=vCoords.at(6*i+2*n+1)->GetValue())
			{
				if (i==0)
				{
					m_BoundBox[2*n]=vCoords.at(6*i+2*n)->GetValue();
					m_BoundBox[2*n+1]=vCoords.at(6*i+2*n+1)->GetValue();
				}
				else
				{
					if (vCoords.at(6*i+2*n)->GetValue()<m_BoundBox[2*n]) m_BoundBox[2*n]=vCoords.at(6*i+2*n)->GetValue();
					if (vCoords.at(6*i+2*n+1)->GetValue()>m_BoundBox[2*n+1]) m_BoundBox[2*n+1]=vCoords.at(6*i+2*n+1)->GetValue();
				}

			}
			else
			{
				if (i==0)
				{
					m_BoundBox[2*n]=vCoords.at(6*i+2*n+1)->GetValue();
					m_BoundBox[2*n+1]=vCoords.at(6*i+2*n)->GetValue();
				}
				else
				{
					if (vCoords.at(6*i+2*n+1)->GetValue()<m_BoundBox[2*n]) m_BoundBox[2*n]=vCoords.at(6*i+2*n+1)->GetValue();
					if (vCoords.at(6*i+2*n)->GetValue()>m_BoundBox[2*n+1]) m_BoundBox[2*n+1]=vCoords.at(6*i+2*n)->GetValue();
				}
			}
		}
	}
	m_BoundBox_CoordSys = m_MeshType;
	m_BoundBoxValid = false;
}

bool CSPrimMultiBox::IsInside(const double* Coord, double tol)
{
	if (Coord==NULL) return false;
	double coords[3]={Coord[0],Coord[1],Coord[2]};
	TransformCoords(coords, true, m_MeshType);
	tol = LocalTolerance(tol);
	for (unsigned int i=0;i<vCoords.size()/6;++i)
	{
		double start[3], stop[3];
		for (unsigned int n=0;n<3;++n)
		{
			start[n]=vCoords.at(6*i+2*n)->GetValue();
			stop[n]=vCoords.at(6*i+2*n+1)->GetValue();
		}
		if (CoordInRange(coords, start, stop, m_MeshType, tol))
			return true;
	}
	return false;
}

unsigned int CSPrimMultiBox::GetQtyBoxes() {return (unsigned int) vCoords.size()/6;}

bool CSPrimMultiBox::Update(std::string *ErrStr)
{
	int EC=0;
	bool bOK=true;
	for (size_t i=0;i<vCoords.size();++i)
	{
		EC=vCoords.at(i)->Evaluate();
		if (EC!=ParameterScalar::PS_NO_ERROR) bOK=false;
		if ((EC!=0)  && (ErrStr!=NULL))
		{
			bOK=false;
			std::stringstream stream;
			stream << std::endl << "Error in MultiBox (ID: " << uiID << "): ";
			ErrStr->append(stream.str());
			PSErrorCode2Msg(EC,ErrStr);
		}
	}
	//update local bounding box
	CalcBoundBox();
	return bOK;
}

bool CSPrimMultiBox::Write2XML(TiXmlElement &elem, bool parameterised)
{
	CSPrimitives::Write2XML(elem,parameterised);
	elem.SetAttribute("QtyBox",(int)vCoords.size()/6);

	for (size_t i=0;i<vCoords.size()/6;++i)
	{
		TiXmlElement SP("StartP");
		WriteTerm(*vCoords.at(i*6),SP,"X",parameterised);
		WriteTerm(*vCoords.at(i*6+2),SP,"Y",parameterised);
		WriteTerm(*vCoords.at(i*6+4),SP,"Z",parameterised);
		elem.InsertEndChild(SP);

		TiXmlElement EP("EndP");
		WriteTerm(*vCoords.at(i*6+1),EP,"X",parameterised);
		WriteTerm(*vCoords.at(i*6+3),EP,"Y",parameterised);
		WriteTerm(*vCoords.at(i*6+5),EP,"Z",parameterised);
		elem.InsertEndChild(EP);
	}
	return true;
}

bool CSPrimMultiBox::ReadFromXML(TiXmlNode &root)
{
	if (CSPrimitives::ReadFromXML(root)==false) return false;;

	TiXmlElement *SP=root.FirstChildElement("StartP");
	TiXmlElement *EP=root.FirstChildElement("EndP");
	if (vCoords.size()!=0) return false;
	int i=0;
	while ((SP!=NULL) && (EP!=NULL))
	{
		for (int n=0;n<6;++n) this->AddCoord(0.0);

		if (ReadTerm(*vCoords.at(i*6),*SP,"X")==false) return false;
		if (ReadTerm(*vCoords.at(i*6+2),*SP,"Y")==false) return false;
		if (ReadTerm(*vCoords.at(i*6+4),*SP,"Z")==false) return false;

		if (ReadTerm(*vCoords.at(i*6+1),*EP,"X")==false) return false;
		if (ReadTerm(*vCoords.at(i*6+3),*EP,"Y")==false) return false;
		if (ReadTerm(*vCoords.at(i*6+5),*EP,"Z")==false) return false;

//		for (int n=0;n<6;++n) fprintf(stderr,"%e ",vCoords.at(i*6+n)->GetValue());
//		fprintf(stderr,"\n");

		SP=SP->NextSiblingElement("StartP");
		EP=EP->NextSiblingElement("EndP");
		++i;
	};
	return true;
}

namespace
{
// a flat box as the ranges it covers along the two directions it extends in
struct Patch
{
	double lo[2], hi[2];
};

// the parts of a outside b: along each direction in turn the parts below and above the range of b,
// what is left within it goes on
void Subtract(Patch a, const Patch& b, std::vector<Patch>& out)
{
	for (int m=0;m<2;++m)
		if ((a.hi[m]<=b.lo[m]) || (b.hi[m]<=a.lo[m]))
		{
			out.push_back(a);
			return;
		}
	for (int m=0;m<2;++m)
	{
		Patch below = a, above = a;
		below.hi[m] = b.lo[m];
		above.lo[m] = b.hi[m];
		if (below.hi[m]>below.lo[m])
			out.push_back(below);
		if (above.hi[m]>above.lo[m])
			out.push_back(above);
		a.lo[m] = std::max(a.lo[m], b.lo[m]);
		a.hi[m] = std::min(a.hi[m], b.hi[m]);
	}
}
}

bool CSPrimMultiBox::AddTriangles(CSTriangles& tri, double tol)
{
	size_t t0 = tri.GetNumTriangles();
	bool cyl = (m_MeshType==CYLINDRICAL);
	int dim = GetDimension();
	// the boxes from their lower to their upper corner; in cylindrical coordinates r>=0 and at most a
	// full turn
	size_t nb = vCoords.size()/6;
	std::vector<double> lo(3*nb), hi(3*nb);
	std::vector<int> box_dim(nb, 0), flat(nb, -1);
	double big = 0;
	for (size_t i=0;i<nb;++i)
	{
		for (int n=0;n<3;++n)
		{
			double a = vCoords.at(6*i+2*n)->GetValue(), b = vCoords.at(6*i+2*n+1)->GetValue();
			lo[3*i+n] = std::min(a, b);
			hi[3*i+n] = std::max(a, b);
			if (!cyl || (n!=1))
				big = std::max(big, std::max(std::fabs(a), std::fabs(b)));
		}
		if (cyl)
		{
			lo[3*i] = std::max(lo[3*i], 0.0);
			hi[3*i] = std::max(hi[3*i], 0.0);
			hi[3*i+1] = std::min(hi[3*i+1], lo[3*i+1]+2*M_PI);
		}
		// an angle only counts away from the axis
		for (int n=0;n<3;++n)
			if ((hi[3*i+n]>lo[3*i+n]) && !(cyl && (n==1) && (hi[3*i]<=0)))
				++box_dim[i];
			else
				flat[i] = n;
	}
	auto add = [&](double* start, double* stop) {
		return cyl ? tri.AddCylindricalBox(start, stop, tol) : tri.AddBox(start, stop);
	};
	for (size_t i=0;i<nb;++i)
	{
		double start[3] = {lo[3*i], lo[3*i+1], lo[3*i+2]}, stop[3] = {hi[3*i], hi[3*i+1], hi[3*i+2]};
		int f = flat[i];
		if ((box_dim[i]<2) || (box_dim[i]==3))
		{
			// a line or a point has no surface
			if (box_dim[i]==3)
				add(start, stop);
			continue;
		}
		if (dim==3)
		{
			// a flat box of a solid: a closed box 1e-12 of the largest coordinate thick, a part of the
			// solid as IsInside() counts it
			double t = 1e-12*big/2;
			if (cyl && (f==1))
				t /= hi[3*i];    // an angle, at the outer radius
			start[f] -= t;
			stop[f] += t;
			add(start, stop);
			continue;
		}
		// a sheet covers its parts once: without the flat boxes before it in the same plane (in cylindrical
		// coordinates also a turn away)
		int k[2] = {(f+1)%3, (f+2)%3};
		int ka = cyl ? ((k[0]==1) ? 0 : ((k[1]==1) ? 1 : -1)) : -1;    // the direction of the angle, if any
		std::vector<Patch> parts(1, Patch{{lo[3*i+k[0]], lo[3*i+k[1]]}, {hi[3*i+k[0]], hi[3*i+k[1]]}});
		for (size_t j=0;j<i;++j)
		{
			double gap = lo[3*j+f]-lo[3*i+f];
			if ((box_dim[j]!=2) || (flat[j]!=f) || ((cyl && (f==1)) ? (std::remainder(gap, 2*M_PI)!=0) : (gap!=0)))
				continue;
			for (double turn : {0.0, -2*M_PI, 2*M_PI})
			{
				if ((turn!=0) && (ka<0))
					break;
				Patch b{{lo[3*j+k[0]], lo[3*j+k[1]]}, {hi[3*j+k[0]], hi[3*j+k[1]]}};
				if (ka>=0)
				{
					b.lo[ka] += turn;
					b.hi[ka] += turn;
				}
				std::vector<Patch> rest;
				for (const Patch& p : parts)
					Subtract(p, b, rest);
				parts.swap(rest);
			}
		}
		for (const Patch& p : parts)
		{
			for (int m=0;m<2;++m)
			{
				start[k[m]] = p.lo[m];
				stop[k[m]] = p.hi[m];
			}
			add(start, stop);
		}
	}
	return tri.GetNumTriangles()>t0;
}
