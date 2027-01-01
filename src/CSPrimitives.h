/*
*	Copyright (C) 2008,2009,2010 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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
/*
 * Author:	Thorsten Liebig
 * Date:	03-12-2008
 * Lib:		CSXCAD
 * Version:	0.1a
 */

#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <atomic>

#include "ParameterObjects.h"
#include "ParameterCoord.h"
#include "CSXCAD_Global.h"
#include "CSObject.h"

class CSPrimPoint;
class CSPrimBox;
class CSPrimMultiBox;
class CSPrimSphere;
	class CSPrimSphericalShell;
class CSPrimCylinder;
	class CSPrimCylindricalShell;
class CSPrimPolygon;
	class CSPrimLinPoly;
	class CSPrimRotPoly;
class CSPrimPolyhedron;
	class CSPrimPolyhedronReader;
class CSPrimCurve;
	class CSPrimWire;
class CSPrimUserDefined;

class CSProperties; //include VisualProperties

class TiXmlNode;
class CSFunctionParser;
class CSTransform;
class CSTriangles;

/*!
	Calculate the distance of a point to a line (defined by start/stop coordinates).
	Foot will return the normalized foot-point on the line. A value between 0..1 means the foot-point is one the given line.
	foot == 0 --> foot-point is on start, foot == 1 --> foot-point is on stop
*/
void CSXCAD_EXPORT Point_Line_Distance(const double P[], const double start[], const double stop[], double &foot, double &dist, CoordinateSystem c_system=UNDEFINED_CS);

//! Check if p is within the box from start to stop, or within the distance tol of it (along the
//! angle of a cylindrical box tol is a length too)
bool CSXCAD_EXPORT CoordInRange(const double* p, const double* start, const double* stop, CoordinateSystem cs_in, double tol=0);

//! Abstract base class for different geometrical primitives.
/*!
 This is an abstract base class for different geometrical primitives like boxes, spheres, cylinders etc.
 IsInside() counts the surface as inside, and a point within the given tolerance of it too
 (a length in the coordinates given; CSPrimUserDefined does not obey it).

 Threads: Update() is the last step that changes a primitive. Afterwards the queries GetBoundBox(),
 GetDimension(), IsInside() and IsInsideBox() change nothing and may run on several threads at once;
 changing a primitive needs exclusive access. GetBoundBox(), GetDimension() and IsInside() update a
 primitive that was never updated or that a setter invalidated, which therefore must not happen while
 other threads read it.
 */
class CSXCAD_EXPORT CSPrimitives : public CSObject
{
public:
	//! \sa CSObject::ObjectKind
	ObjectKind GetObjectKind() const {return PRIMITIVE;}

	virtual ~CSPrimitives();

	virtual void Init();

	//! Primitive type definitions.
	enum PrimitiveType
	{
		POINT,BOX,MULTIBOX,SPHERE,SPHERICALSHELL,CYLINDER,CYLINDRICALSHELL,POLYGON,LINPOLY,ROTPOLY,POLYHEDRON,CURVE,WIRE,USERDEFINED,
		POLYHEDRONREADER
	};

	//! Set or change the property for this primitive.
	void SetProperty(CSProperties *prop);
	//! Get the property for this primitive: its owner, NULL if that is not a property.
	CSProperties* GetProperty() const;

	ParameterSet* GetParameterSet() {return clParaSet;}

	//! Getthe unique ID for this primitive.
	unsigned int GetID() {return uiID;}
	//! Change the unique ID for this primitive. This is not recommended! Be sure what you are doing!
	void SetID(unsigned int ID) {uiID=ID;}

	//! Get the type of this primitive. \sa PrimitiveType
	int GetType() {return Type;}
	
	std::string GetTypeName() {return PrimTypeName;}

	//! Get type, ID and property (if there is one) for a message, e.g. "Box (ID: 3) of 'copper'".
	std::string GetDescription() const;

	//! Create a copy of ths primitive with different property.
	virtual CSPrimitives* GetCopy(CSProperties *prop=NULL) {return new CSPrimitives(this,prop);}

	//! Get the bounding box (for the given mesh type) for this special primitive, as Update() stored it,
	//! updating the primitive first if a setter invalidated it; returns false if the box is not accurate.
	//! \sa GetBoundBoxCoordSystem
	bool GetBoundBox(double dBoundBox[6], bool PreserveOrientation=false);

	virtual CoordinateSystem GetBoundBoxCoordSystem() const {return m_BoundBox_CoordSys;}

	//! The number of axes along which the bounding box extends, in the coordinates of GetBoundBoxCoordSystem(),
	//! e.g. 2 for a sheet in a plane of the coordinate system. Not the dimension of the primitive (see
	//! GetDimension()): a diagonal wire is a curve (1) in a box of dimension 2 or 3.
	int GetBoundBoxDimension();

	//! Get the dimension of this primitive: 3 for a body, 2 for a surface, 1 for a curve, 0 for a point
	virtual int GetDimension();

	//! Check if given Coordinate (in the given mesh type) is inside the Primitive.
	virtual bool IsInside(const double* Coord, double tol=0) {UNUSED(Coord);UNUSED(tol);return false;}

	//! Check if the primitive is inside a given box (box must be specified in the bounding box coordinate system)
	//! @return -1 if not, +1 if it is, 0 if unknown
	virtual int IsInsideBox(const double*  boundbox);

	//! Append the surface of this primitive as triangles: x, y, z of each vertex to \a vertices, three
	//! indices into all of \a vertices for each triangle to \a triangles. Cartesian coordinates in drawing
	//! units, with the transformation applied.
	/*!
	  A solid gives closed surfaces oriented outwards: the normal (b-a)x(c-a) of a triangle a, b, c points
	  out of the solid, so the wall of a cavity faces the cavity, and the solid is where the winding number
	  of the triangles is positive. A solid that is a union (a MultiBox, a wire, a profile turned across
	  its axis) may give several closed surfaces that overlap. A 2D primitive gives an open surface that
	  covers it once, also where its parts overlap.

	  \a tol: the largest distance of a curved surface from its triangles, in drawing units, positive (0 or
	  less gives the fewest segments, 16 per circle). Their number grows with the size over tol: a sphere
	  of radius 1 takes about 17 M triangles at tol 1e-6. An arc gets at most 4096, so a tol below about
	  1e-6 of the radius may not be met. Returns false, and appends nothing, if the primitive
	  has no surface (a point or a curve) or cannot give one (user defined). Updates the primitive first
	  if a setter invalidated it.

	  What has no surface of its own is given by GetLines() and GetPoints().
	  */
	bool GetTriangles(std::vector<double>& vertices, std::vector<unsigned int>& triangles, double tol);

	//! Append the lines of this primitive: x, y, z of each vertex to \a vertices, two indices into all of
	//! \a vertices for each segment to \a lines. Coordinates and \a tol as for GetTriangles().
	/*!
	  These are the parts with an extent along one direction only, which have no surface: a curve, a wire
	  or a cylinder without a radius, a box or a polygon which is a line, and such boxes of a MultiBox.
	  Not the edges of a surface or a solid, and not the axis of a wire or cylinder with a radius. A curve
	  gives straight segments between its points, also in cylindrical coordinates; an arc (a box along
	  alpha, a turned point) is split within \a tol. Returns false, and appends nothing, if there are none.
	  */
	bool GetLines(std::vector<double>& vertices, std::vector<unsigned int>& lines, double tol);

	//! Append the points of this primitive, x, y, z of each to \a points: a point, or a box, curve or other
	//! primitive of no size. Returns false, and appends nothing, if there are none.
	bool GetPoints(std::vector<double>& points);

	//! Check whether this primitive was used. (--> IsInside() return true) \sa SetPrimitiveUsed
	bool GetPrimitiveUsed() {return m_Primtive_Used.load(std::memory_order_relaxed);}
	//! Set the primitve uses flag. \sa GetPrimitiveUsed
	void SetPrimitiveUsed(bool val) {m_Primtive_Used.store(val, std::memory_order_relaxed);}

	//! Set or change the priotity for this primitive.
	void SetPriority(int val) {iPriority=val;}
	//! Get the priotity for this primitive.
	int GetPriority() {return iPriority;}

	//! Update this primitive with respect to the parameters set.
	virtual bool Update(std::string *ErrStr=NULL) {UNUSED(ErrStr);return true;}
	//! Write this primitive to a XML-node.
	virtual bool Write2XML(TiXmlElement &elem, bool parameterised=true);
	//! Read this primitive from a XML-node.
	virtual bool ReadFromXML(TiXmlNode &root);

	//! Get the corresponing Box-Primitive or NULL in case of different type.
	CSPrimBox* ToBox() { return ( Type == BOX ) ? (CSPrimBox*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing MultiBox-Primitive or NULL in case of different type.
	CSPrimMultiBox* ToMultiBox() { return ( Type == MULTIBOX ) ? (CSPrimMultiBox*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Sphere-Primitive or NULL in case of different type.
	CSPrimSphere* ToSphere() { return ( Type == SPHERE ) ? (CSPrimSphere*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing SphereicalShell-Primitive or NULL in case of different type.
	CSPrimSphericalShell* ToSphericalShell() { return ( Type == SPHERICALSHELL ) ? (CSPrimSphericalShell*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Cylinder-Primitive or NULL in case of different type.
	CSPrimCylinder* ToCylinder() { return ( Type == CYLINDER ) ? (CSPrimCylinder*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing CylindricalShell-Primitive or NULL in case of different type.
	CSPrimCylindricalShell* ToCylindricalShell() { return ( Type == CYLINDRICALSHELL ) ? (CSPrimCylindricalShell*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Polygon-Primitive or NULL in case of different type.
	CSPrimPolygon* ToPolygon() { return ( Type == POLYGON ) ? (CSPrimPolygon*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing LinPoly-Primitive or NULL in case of different type.
	CSPrimLinPoly* ToLinPoly() { return ( Type == LINPOLY ) ? (CSPrimLinPoly*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Cylinder-Primitive or NULL in case of different type.
	CSPrimRotPoly* ToRotPoly() { return ( Type == ROTPOLY ) ? (CSPrimRotPoly*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Polyhedron-Primitive or NULL in case of different type.
	CSPrimPolyhedron* ToPolyhedron() { return ( Type == POLYHEDRON ) ? (CSPrimPolyhedron*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Polyhedron-Import-Primitive or NULL in case of different type.
	CSPrimPolyhedronReader* ToPolyhedronReader() { return ( Type == POLYHEDRONREADER ) ? (CSPrimPolyhedronReader*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Curve-Primitive or NULL in case of different type.
	CSPrimCurve* ToCurve() { return ( Type == CURVE ) ? (CSPrimCurve*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Wire-Primitive or NULL in case of different type.
	CSPrimWire* ToWire() { return ( Type == WIRE ) ? (CSPrimWire*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing UserDefined-Primitive or NULL in case of different type.
	CSPrimUserDefined* ToUserDefined() { return ( Type == USERDEFINED ) ? (CSPrimUserDefined*) this : 0; } /// Cast Primitive to a more defined type. Will return null if not of the requested type.
	//! Get the corresponing Point-Primitive or 0 in case of different type.
	CSPrimPoint* ToPoint() { return ( Type == POINT ) ? (CSPrimPoint*) this : 0; } //!< Cast Primitive to a more defined type. Will return 0 if not of the requested type.

	bool operator<(CSPrimitives& vgl) { return iPriority<vgl.GetPriority();}
	bool operator>(CSPrimitives& vgl) { return iPriority>vgl.GetPriority();}
	bool operator==(CSPrimitives& vgl) { return iPriority==vgl.GetPriority();}
	bool operator!=(CSPrimitives& vgl) { return iPriority!=vgl.GetPriority();}

	//! Define the input type for the weighting coordinate system 0=cartesian, 1=cylindrical, 2=spherical
	void SetCoordInputType(CoordinateSystem type, bool doUpdate=true) {m_MeshType=type; if (doUpdate) Update();}
	//! Get the input type for the weighting coordinate system 0=cartesian, 1=cylindrical, 2=spherical
	CoordinateSystem GetCoordInputType() const {return m_MeshType;}

	//! Define the coordinate system this primitive is defined in (may be different to the input mesh type) \sa SetCoordInputType
	void SetCoordinateSystem(CoordinateSystem cs) {Invalidate(); m_PrimCoordSystem=cs;}
	//! Read the coordinate system for this primitive (may be different to the input mesh type) \sa GetCoordInputType
	CoordinateSystem GetCoordinateSystem() const {return m_PrimCoordSystem;}

	//! Get the CSTransform if it exists already or create a new one
	CSTransform* GetTransform();

	//! Check if this primitive has a transformation attached. It will not create one if it does not.
	bool HasTransform() const;

	//! Show status of this primitve
	virtual void ShowPrimitiveStatus(std::ostream& stream);

protected:
	CSPrimitives(ParameterSet* paraSet, CSProperties* prop);
	CSPrimitives(CSPrimitives* prim, CSProperties *prop=NULL);
	CSPrimitives(unsigned int ID, ParameterSet* paraSet, CSProperties* prop);

	//! Invalidate some cached data, e.g. object dimension and bounding box, should be called when data is modified
	virtual void Invalidate();

	//! Work out the bounding box (in the mesh coordinate system, or m_BoundBox_CoordSys; start and stop as
	//! given where a primitive has them), its coordinate system, whether it is accurate and the dimension of
	//! this primitive from its current values, and store them: the last step of Update(). \sa GetBoundBox
	virtual void CalcBoundBox();
	//! The geometry of GetTriangles(), GetLines() and GetPoints(), appended by a primitive that is up to
	//! date, in its own Cartesian coordinates: the caller applies the transformation, and \a tol is the
	//! largest distance of a curve or curved surface from its segments or triangles in these coordinates.
	//! False if it has no surface; GetTriangles() then drops the triangles appended.
	virtual bool AddGeometry(CSTriangles& tri, double tol) {UNUSED(tri);UNUSED(tol);return false;}

	//! Apply (invers) transformation to the given coordinate in the given coordinate system
	void TransformCoords(double* Coord, bool invers, CoordinateSystem cs_in) const;
	//! The tolerance tol (a length in the global coordinates) in the coordinates of this primitive
	//! before its transformation
	double LocalTolerance(double tol) const;

	unsigned int uiID;
	int iPriority;
	CoordinateSystem m_PrimCoordSystem;
	CoordinateSystem m_MeshType;
	PrimitiveType Type;
	ParameterSet* clParaSet;
	CSTransform* m_Transform;
	std::string PrimTypeName;
	std::atomic<bool> m_Primtive_Used;   //!< atomic: the lookups may run on several threads

	//internal bounding box, updated by Update(), can be used to speedup IsInside
	bool m_BoundBoxValid;
	double m_BoundBox[6];
	CoordinateSystem m_BoundBox_CoordSys;

	int m_Dimension;
};


