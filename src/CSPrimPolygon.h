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

#pragma once

#include "CSPrimitives.h"

//! 2D Polygon Primitive
/*!
 This is an area polygon primitive defined by a number of points in space.
 Warning: This primitive currently can only be defined in Cartesian coordinates.
 */
class CSXCAD_EXPORT CSPrimPolygon : public CSPrimitives
{
public:
	CSPrimPolygon(ParameterSet* paraSet, CSProperties* prop);
	CSPrimPolygon(CSPrimPolygon* primPolygon, CSProperties *prop=NULL);
	CSPrimPolygon(unsigned int ID, ParameterSet* paraSet, CSProperties* prop);
	virtual ~CSPrimPolygon();

	virtual CSPrimPolygon* GetCopy(CSProperties *prop=NULL);

	void SetCoord(int index, double val);
	void SetCoord(int index, const std::string val);

	void AddCoord(double val);
	void AddCoord(const std::string val);

	void RemoveCoords(int index);
	void ClearCoords() {Invalidate(); vCoords.clear();}

	double GetCoord(int index);
	ParameterScalar* GetCoordPS(int index);

	size_t GetQtyCoords();
	double* GetAllCoords(size_t &Qty, double* array);

	void SetNormDir(int dir);

	int GetNormDir() {return m_NormDir;}

	void SetElevation(double val) {Invalidate(); Elevation.SetValue(val);}
	void SetElevation(const char* val) {Invalidate(); Elevation.SetValue(val);}

	double GetElevation() {return Elevation.GetValue();}
	ParameterScalar* GetElevationPS() {return &Elevation;}

	virtual bool IsInside(const double* Coord, double tol=0);

	virtual bool Update(std::string *ErrStr=NULL);
	virtual bool Write2XML(TiXmlElement &elem, bool parameterised=true);
	virtual bool ReadFromXML(TiXmlNode &root);

protected:
	//! \sa CSPrimitives::GetTriangles
	virtual bool AddTriangles(CSTriangles& tri, double tol);
	virtual void CalcBoundBox();
	//! the dimension of the points: 2 if they span an area, 1 for a line, 0 for a point or none; as
	//! CSTriangles::PolygonRegion() takes them, points closer than 1e-12 of their size (more far from the
	//! origin) are one, and a point that close to a line is on it
	int PointsDimension() const;
	//! \a x, \a y (along (norm+1)%3 and (norm+2)%3) inside the polygon, or within \a tol of its edges
	bool IsInsidePolygon(double x, double y, double tol) const;
	//! sort the edges into strips across y, so that IsInsidePolygon() only looks at those near the point
	void SortEdges();
	//! the strip that holds \a y, for a \a y outside of the polygon the first or last one
	size_t GetStrip(double y) const;
	//! the points of the polygon in its plane (\a u, \a v along (norm+1)%3 and (norm+2)%3) with the loops
	//! around and the triangles of what IsInside() counts as inside, see CSTriangles::PolygonRegion()
	bool Region(std::vector<double>& u, std::vector<double>& v, std::vector<std::vector<size_t>>& loops,
	            std::vector<size_t>& tris) const;
	//! the points of the polygon in its plane, \a u, \a v along (norm+1)%3 and (norm+2)%3
	void Ring(std::vector<double>& u, std::vector<double>& v) const;
	//! for points \a u, \a v on one line: \a i0 and \a i1, the two furthest apart, whose segment a closed
	//! path through the points covers; false if they are one point
	static bool LineEnds(const std::vector<double>& u, const std::vector<double>& v, size_t& i0, size_t& i1);
	///Vector describing the polygon, x1,y1,x2,y2 ... xn,yn
	std::vector<ParameterScalar> vCoords;
	///The polygon plane normal direction
	int m_NormDir;
	///The polygon plane elevation in direction of the normal vector
	ParameterScalar Elevation;
	struct Edge {double x1, y1, x2, y2;};
	///The edges that pass through each strip, up to date as the bounding box
	std::vector<std::vector<Edge>> m_Strips;
	double m_StripStart, m_StripsPerLength;
};

