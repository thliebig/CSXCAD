/*
*	Copyright (C) 2026 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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

#include <vector>
#include <cstddef>
#include <functional>
#include <string>

class CSTransform;

//! The geometry of a primitive while it is built: its surface as triangles, and the lines and points of
//! its parts without one, as CSPrimitives::GetTriangles(), GetLines() and GetPoints() hand them out, and
//! the helpers the primitives build it with. Internal: this header is not installed.
class CSTriangles
{
public:
	//! drop the vertices and triangles from \a num_vertices and \a num_triangles on
	void Truncate(size_t num_vertices, size_t num_triangles);

	size_t GetNumVertices() const {return m_Vertices.size()/3;}
	size_t GetNumTriangles() const {return m_Triangles.size()/3;}
	//! exchange the vertices and triangles with \a vertices and \a triangles, e.g. to append to these
	void Swap(std::vector<double>& vertices, std::vector<unsigned int>& triangles) {m_Vertices.swap(vertices); m_Triangles.swap(triangles);}

	unsigned int AddVertex(double x, double y, double z);
	unsigned int AddVertex(const double p[3]);
	void AddTriangle(unsigned int a, unsigned int b, unsigned int c);
	//! the quad a, b, c, d (in this order around it) as two triangles
	void AddQuad(unsigned int a, unsigned int b, unsigned int c, unsigned int d);
	//! the line along \a points (x, y, z each): a segment between any two consecutive ones which differ,
	//! a single point if none do
	void AddPath(const std::vector<double>& points);
	//! x, y, z of each vertex of the lines, and two indices into these per segment
	const std::vector<double>& GetLineVertices() const {return m_LineVertices;}
	const std::vector<unsigned int>& GetLines() const {return m_Lines;}
	//! x, y, z of each point
	const std::vector<double>& GetPoints() const {return m_Points;}
	//! a grid of nu x nv vertices (idx[i*nv+j]) as quads (i,j), (i+1,j), (i+1,j+1), (i,j+1), closed along u
	//! and/or v if requested
	void AddGrid(const std::vector<unsigned int>& idx, size_t nu, size_t nv, bool wrap_u=false, bool wrap_v=false);
	//! triangles from \a centre to consecutive vertices of \a ring, closed if requested
	void AddFan(unsigned int centre, const std::vector<unsigned int>& ring, bool closed);
	//! a planar polygon through the vertices \a ring (any orientation) as PolygonRegion() has it, oriented
	//! so that its normals point along \a normal; a crossing of edges adds a vertex; \a what names it in
	//! warnings
	bool AddPolygon(const std::vector<unsigned int>& ring, const double normal[3], const std::string& what);
	//! The filled area of a polygon, as its border and as triangles
	/*!
	  The polygon is the closed ring of points \a u, \a v, in any orientation; its edges may touch or
	  cross. Filled is what CSPrimPolygon::IsInside() counts as inside: where the winding number is not 0.

	  \a loops: the border, e.g. for the walls of an extruded polygon: counter-clockwise around an
	  outline, clockwise around a hole, so that the filled side is always on the left.
	  \a tris: the area, three indices per triangle, counter-clockwise.
	  Both are indices into \a u, \a v and share their points, so that walls and caps fit together.

	  \a u, \a v, \a w gain a point where edges cross. \a w is a third coordinate that is only carried
	  along, interpolated at such a point (the height of a polyhedron's face that is not quite flat).

	  Points closer than 1e-12 of the polygon's size (more far from the origin) count as one, and a
	  point that close to an edge as on it.

	  Returns false if nothing is filled. Warns, naming the polygon by \a what, if the triangles may
	  not follow the outline: a hole found no bridge to its outline, or no ear was left to clip.
	  */
	static bool PolygonRegion(std::vector<double>& u, std::vector<double>& v, std::vector<double>& w,
	                          std::vector<std::vector<size_t>>& loops, std::vector<size_t>& tris,
	                          const std::string& what);

	//! reverse the orientation of the triangles from \a first_triangle on
	void Flip(size_t first_triangle=0);
	//! orient the triangles from \a first_triangle on, which form closed surfaces: consistently
	//! across shared edges, then every connected part by \a side, asked at a point c in the part's
	//! largest triangle with its unit normal n: whether the inside lies in front of it and behind it.
	//! With the inside on both sides, a flat part is a wall between two bodies that touch, not a surface,
	//! and is removed; otherwise the same answer for both sides, or no \a side, turns the part outwards by
	//! its signed volume, which takes it for a body of its own, also the wall of a cavity
	void OrientOutwards(size_t first_triangle=0,
	                    const std::function<void(const double* c, const double* n, bool& front, bool& back)>& side={});
	//! the signed volume of the triangles from \a first_triangle on, which form closed surfaces:
	//! positive if they face outwards
	double Volume(size_t first_triangle=0) const;
	//! apply \a transform (may be NULL) to the lines, the points and the vertices from \a first_vertex on; a
	//! reflection also reverses the triangles from \a first_triangle on, so that solids stay oriented outwards
	void Transform(CSTransform* transform, size_t first_vertex=0, size_t first_triangle=0);

	//! number of segments for an arc of \a angle (rad) and \a radius whose chords stay within \a tol
	//! of it: 16 for a full circle (proportionally fewer for a part of it), 32, 64, ... up to 4096. So the
	//! corners of a circle are also corners of a larger one around the same axis, which therefore encloses it,
	//! however little larger it is (a wall made of two bodies). That needs full circles to begin at the angle 0
	static unsigned int ArcSegments(double angle, double radius, double tol);
	//! whether the angle \a da (rad) is a full turn or more, give or take rounding
	static bool FullTurn(double da);

	// Shapes shared by several primitives, in Cartesian coordinates; tol: the largest distance of a
	// curved surface from its triangles. Each returns the dimension of the surface or solid it added, 0
	// for none: a box or cylinder without one is added as a line or a point.

	//! the box from \a start to \a stop: closed if it has an extent along all axes, a rectangle (normal
	//! along the axis without extent) if along two
	int AddBox(const double start[3], const double stop[3]);
	//! the box from \a start to \a stop in cylindrical coordinates (r, alpha, z), alpha in rad
	int AddCylindricalBox(const double start[3], const double stop[3], double tol);
	//! the sphere around \a centre
	int AddSphere(const double centre[3], double radius, double tol);
	//! the cylinder along \a p0 to \a p1, a tube from \a r_in to \a r_out if r_in>0, only its wall (a sheet)
	//! if r_in==r_out; its axis as a line if r_out<=0
	int AddCylinder(const double p0[3], const double p1[3], double r_in, double r_out, double tol);

protected:
	std::vector<double> m_Vertices;        //!< x, y, z of each vertex
	std::vector<unsigned int> m_Triangles; //!< three vertex indices per triangle
	std::vector<double> m_LineVertices;    //!< x, y, z of each vertex of a line
	std::vector<unsigned int> m_Lines;     //!< two line vertex indices per segment
	std::vector<double> m_Points;          //!< x, y, z of each point
};
