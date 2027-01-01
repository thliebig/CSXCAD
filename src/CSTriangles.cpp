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

#define _USE_MATH_DEFINES
#include <cmath>
#include <algorithm>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <numeric>
#include <utility>

#include "CSTriangles.h"
#include "CSTransform.h"

void CSTriangles::Truncate(size_t num_vertices, size_t num_triangles)
{
	m_Vertices.resize(3*std::min(num_vertices, GetNumVertices()));
	m_Triangles.resize(3*std::min(num_triangles, GetNumTriangles()));
}

unsigned int CSTriangles::AddVertex(double x, double y, double z)
{
	m_Vertices.push_back(x);
	m_Vertices.push_back(y);
	m_Vertices.push_back(z);
	return (unsigned int)(m_Vertices.size()/3 - 1);
}

unsigned int CSTriangles::AddVertex(const double p[3])
{
	return AddVertex(p[0], p[1], p[2]);
}

void CSTriangles::AddTriangle(unsigned int a, unsigned int b, unsigned int c)
{
	// a collapsed triangle, e.g. at the axis of a revolved profile or the pole of a sphere
	if ((a==b) || (b==c) || (a==c))
		return;
	m_Triangles.push_back(a);
	m_Triangles.push_back(b);
	m_Triangles.push_back(c);
}

void CSTriangles::AddQuad(unsigned int a, unsigned int b, unsigned int c, unsigned int d)
{
	AddTriangle(a, b, c);
	AddTriangle(a, c, d);
}

void CSTriangles::AddPath(const std::vector<double>& points)
{
	const size_t n = points.size()/3, none = m_Lines.size();
	auto add = [&](size_t i) {
		m_LineVertices.insert(m_LineVertices.end(), &points[3*i], &points[3*i]+3);
		return (unsigned int)(m_LineVertices.size()/3 - 1);
	};
	unsigned int last = 0;
	for (size_t i=1; i<n; ++i)
	{
		if (std::equal(&points[3*i], &points[3*i]+3, &points[3*i-3]))
			continue;
		if (m_Lines.size()==none)
			last = add(i-1);
		m_Lines.push_back(last);
		last = add(i);
		m_Lines.push_back(last);
	}
	if ((n>0) && (m_Lines.size()==none))
		m_Points.insert(m_Points.end(), points.begin(), points.begin()+3);
}

void CSTriangles::AddGrid(const std::vector<unsigned int>& idx, size_t nu, size_t nv, bool wrap_u, bool wrap_v)
{
	if ((nu<2) || (nv<2))
		return;
	size_t iu_end = wrap_u ? nu : nu-1;
	size_t iv_end = wrap_v ? nv : nv-1;
	for (size_t i=0; i<iu_end; ++i)
		for (size_t j=0; j<iv_end; ++j)
		{
			size_t i1 = (i+1)%nu, j1 = (j+1)%nv;
			AddQuad(idx[i*nv+j], idx[i1*nv+j], idx[i1*nv+j1], idx[i*nv+j1]);
		}
}

void CSTriangles::AddFan(unsigned int centre, const std::vector<unsigned int>& ring, bool closed)
{
	size_t n = ring.size();
	if (n<2)
		return;
	for (size_t k=0; k+1<n; ++k)
		AddTriangle(centre, ring[k], ring[k+1]);
	if (closed && (n>2))
		AddTriangle(centre, ring[n-1], ring[0]);
}

namespace
{
// a point of a polygon in its plane (u, v), and its coordinate w along the third axis
struct PPt
{
	double u, v, w;
};

// twice the signed area of the triangle a, b, c
double Orient2(const PPt& a, const PPt& b, const PPt& c)
{
	return (b.u-a.u)*(c.v-a.v) - (b.v-a.v)*(c.u-a.u);
}

bool SamePos(const PPt& a, const PPt& b)
{
	return (a.u==b.u) && (a.v==b.v);
}

double Cross2(double au, double av, double bu, double bv)
{
	return au*bv - av*bu;
}

// the direction d strictly inside the angle from direction a counter-clockwise to direction b
bool InSector(double au, double av, double bu, double bv, double du, double dv)
{
	double ab = Cross2(au, av, bu, bv);
	if ((ab>0) || ((ab==0) && (au*bu+av*bv<0)))   // up to 180 degree
		return (Cross2(au, av, du, dv)>0) && (Cross2(du, dv, bu, bv)>0);
	// more than 180 degree: not in the closed angle from b to a
	return !((Cross2(bu, bv, du, dv)>=0) && (Cross2(du, dv, au, av)>=0));
}

// p (on the line through a and b) within the closed segment a, b
bool OnSegment(const PPt& a, const PPt& b, const PPt& p)
{
	return (std::min(a.u, b.u)<=p.u) && (p.u<=std::max(a.u, b.u)) && (std::min(a.v, b.v)<=p.v) && (p.v<=std::max(a.v, b.v));
}

// the closed segments a, b and c, d have a point in common
bool SegmentsMeet(const PPt& a, const PPt& b, const PPt& c, const PPt& d)
{
	double o1 = Orient2(a, b, c), o2 = Orient2(a, b, d), o3 = Orient2(c, d, a), o4 = Orient2(c, d, b);
	if ((((o1>0) && (o2<0)) || ((o1<0) && (o2>0))) && (((o3>0) && (o4<0)) || ((o3<0) && (o4>0))))
		return true;
	return ((o1==0) && OnSegment(a, b, c)) || ((o2==0) && OnSegment(a, b, d)) ||
	       ((o3==0) && OnSegment(c, d, a)) || ((o4==0) && OnSegment(c, d, b));
}

// a and b closer than eps (along each axis)
bool Near(const PPt& a, const PPt& b, double eps)
{
	return (std::fabs(a.u-b.u)<=eps) && (std::fabs(a.v-b.v)<=eps);
}

// p closer than eps to the segment a, b, between its ends
bool NearSegment(const PPt& a, const PPt& b, const PPt& p, double eps)
{
	double du = b.u-a.u, dv = b.v-a.v, len2 = du*du+dv*dv;
	double t = (p.u-a.u)*du + (p.v-a.v)*dv;
	if ((t<=0) || (t>=len2))
		return false;
	double o = Orient2(a, b, p);
	return o*o<=eps*eps*len2;
}

// pairs of edges (i, i+1 of the ring) whose boxes, grown by pad, overlap, by a sweep along u
template <class F>
void ForOverlappingEdges(const std::vector<PPt>& P, double pad, F f)
{
	size_t n = P.size();
	std::vector<double> lo(n), hi(n);
	std::vector<size_t> E(n);
	for (size_t i=0; i<n; ++i)
	{
		lo[i] = std::min(P[i].u, P[(i+1)%n].u)-pad;
		hi[i] = std::max(P[i].u, P[(i+1)%n].u)+pad;
		E[i] = i;
	}
	std::sort(E.begin(), E.end(), [&lo](size_t a, size_t b) {return lo[a]<lo[b];});
	for (size_t x=0; x<n; ++x)
	{
		size_t i = E[x];
		double vlo = std::min(P[i].v, P[(i+1)%n].v)-2*pad, vhi = std::max(P[i].v, P[(i+1)%n].v)+2*pad;
		for (size_t y=x+1; (y<n) && (lo[E[y]]<=hi[i]); ++y)
		{
			size_t j = E[y];
			if ((std::max(P[j].v, P[(j+1)%n].v)<vlo) || (std::min(P[j].v, P[(j+1)%n].v)>vhi))
				continue;
			f(i, j);
		}
	}
}

// no edges touch or cross, apart from neighbours sharing their point, and no point comes closer
// than eps to another one or to an edge
bool RingIsSimple(const std::vector<PPt>& P, double eps)
{
	size_t n = P.size();
	for (size_t i=0; i<n; ++i)
	{
		// close points along the ring, and neighbours turning back along each other (a spike)
		const PPt &a = P[(i+n-1)%n], &b = P[i], &c = P[(i+1)%n];
		if (Near(b, c, eps) || Near(a, c, eps) || NearSegment(a, b, c, eps) || NearSegment(b, c, a, eps))
			return false;
	}
	bool simple = true;
	ForOverlappingEdges(P, eps, [&](size_t i, size_t j) {
		if (!simple || (j==(i+1)%n) || (i==(j+1)%n))
			return;
		const PPt &a = P[i], &b = P[(i+1)%n], &c = P[j], &d = P[(j+1)%n];
		if (SegmentsMeet(a, b, c, d) || Near(a, c, eps) || Near(a, d, eps) || Near(b, c, eps) || Near(b, d, eps) ||
		    NearSegment(a, b, c, eps) || NearSegment(a, b, d, eps) || NearSegment(c, d, a, eps) || NearSegment(c, d, b, eps))
			simple = false;
	});
	return simple;
}

double LoopArea2(const std::vector<PPt>& P, const std::vector<size_t>& L)
{
	// relative to a point of the loop: far from the origin the products would cancel
	const PPt& o = P[L[0]];
	double a = 0;
	for (size_t i=0; i<L.size(); ++i)
	{
		const PPt &p = P[L[i]], &q = P[L[(i+1)%L.size()]];
		a += (p.u-o.u)*(q.v-o.v) - (q.u-o.u)*(p.v-o.v);
	}
	return a;
}

// cut the edges of the ring of the first n points of P where they cross: each crossing point is
// appended to P and cuts both edges
void CutAtCrossings(std::vector<PPt>& P, size_t n, std::vector<std::vector<size_t>>& cut)
{
	ForOverlappingEdges(P, 0, [&](size_t i, size_t j) {
		size_t i1 = (i+1)%n, j1 = (j+1)%n;
		double o1 = Orient2(P[i], P[i1], P[j]), o2 = Orient2(P[i], P[i1], P[j1]);
		double o3 = Orient2(P[j], P[j1], P[i]), o4 = Orient2(P[j], P[j1], P[i1]);
		if ((((o1>0) && (o2<0)) || ((o1<0) && (o2>0))) && (((o3>0) && (o4<0)) || ((o3<0) && (o4>0))))
		{
			double t = o3/(o3-o4);
			PPt x = {P[i].u+t*(P[i1].u-P[i].u), P[i].v+t*(P[i1].v-P[i].v), P[i].w+t*(P[i1].w-P[i].w)};
			P.push_back(x);
			cut[i].push_back(P.size()-1);
			cut[j].push_back(P.size()-1);
		}
	});
}

// any point of P on an edge or closer than eps to it (also where a third edge crosses) cuts it, by
// a sweep along u
void CutAtClosePoints(const std::vector<PPt>& P, size_t n, double eps, std::vector<std::vector<size_t>>& cut)
{
	std::vector<size_t> E(n), Q(P.size());
	std::iota(E.begin(), E.end(), 0);
	std::iota(Q.begin(), Q.end(), 0);
	auto lo = [&](size_t e) {return std::min(P[e].u, P[(e+1)%n].u)-eps;};
	std::sort(E.begin(), E.end(), [&](size_t a, size_t b) {return lo(a)<lo(b);});
	std::sort(Q.begin(), Q.end(), [&P](size_t a, size_t b) {return P[a].u<P[b].u;});
	size_t q0 = 0;
	for (size_t e : E)
	{
		double hi = std::max(P[e].u, P[(e+1)%n].u)+eps;
		while ((q0<Q.size()) && (P[Q[q0]].u<lo(e)))
			++q0;
		for (size_t q=q0; (q<Q.size()) && (P[Q[q]].u<=hi); ++q)
			if (NearSegment(P[e], P[(e+1)%n], P[Q[q]], eps))
				cut[e].push_back(Q[q]);
	}
}

// one id per position: points of P closer than eps are one, the first of them
std::vector<size_t> MergePoints(const std::vector<PPt>& P, double eps)
{
	std::vector<size_t> id(P.size());
	std::iota(id.begin(), id.end(), 0);
	auto root = [&id](size_t a) {
		while (id[a]!=a)
		{
			id[a] = id[id[a]];
			a = id[a];
		}
		return a;
	};
	std::vector<size_t> by_u(P.size());
	std::iota(by_u.begin(), by_u.end(), 0);
	std::sort(by_u.begin(), by_u.end(), [&P](size_t a, size_t b) {return P[a].u<P[b].u;});
	for (size_t x=0; x<by_u.size(); ++x)
		for (size_t y=x+1; (y<by_u.size()) && (P[by_u[y]].u-P[by_u[x]].u<=eps); ++y)
			if (std::fabs(P[by_u[y]].v-P[by_u[x]].v)<=eps)
			{
				size_t a = root(by_u[x]), b = root(by_u[y]);
				id[std::max(a, b)] = std::min(a, b);
			}
	for (size_t i=0; i<id.size(); ++i)
		id[i] = root(i);
	return id;
}

// a piece of an edge between two cuts, from point a to point b, covered w times in this direction
struct Seg
{
	size_t a, b;
	int w;
};

// the pieces of the edges of the ring of the first n points of P between their cuts (sorted along
// each edge here), from id to id, each with how often the ring covers it in its direction, net
std::vector<Seg> Pieces(const std::vector<PPt>& P, size_t n, std::vector<std::vector<size_t>>& cut,
                        const std::vector<size_t>& id)
{
	std::map<std::pair<size_t, size_t>, int> count;
	for (size_t i=0; i<n; ++i)
	{
		const PPt &a = P[i], &b = P[(i+1)%n];
		std::vector<size_t>& c = cut[i];
		std::sort(c.begin(), c.end(), [&](size_t p, size_t q) {
			return (P[p].u-a.u)*(b.u-a.u)+(P[p].v-a.v)*(b.v-a.v) < (P[q].u-a.u)*(b.u-a.u)+(P[q].v-a.v)*(b.v-a.v);
		});
		size_t prev = id[i];
		c.push_back((i+1)%n);
		for (size_t p : c)
		{
			size_t q = id[p];
			if (q==prev)
				continue;
			if (prev<q)
				++count[std::make_pair(prev, q)];
			else
				--count[std::make_pair(q, prev)];
			prev = q;
		}
	}
	std::vector<Seg> S;
	for (const auto& c : count)
		if (c.second>0)
			S.push_back({c.first.first, c.first.second, c.second});
		else if (c.second<0)
			S.push_back({c.first.second, c.first.first, -c.second});
	return S;
}

// a piece of the boundary, from point from to point to, the filled side on its left
struct Edge
{
	size_t from, to;
};

// the pieces S that have a non-zero winding number on exactly one side, turned to have it on the left
std::vector<Edge> Boundary(const std::vector<PPt>& P, const std::vector<Seg>& S)
{
	// the pieces in strips across the rays below, for both directions of them (v, and -u of the
	// turned points), so that a ray counts only the pieces in its strip: each piece is in the strips
	// from that of one end to that of the other
	size_t K = static_cast<size_t>(std::sqrt(static_cast<double>(S.size())))+1;
	std::vector<std::vector<size_t>> strips[2];
	double s_lo[2], s_h[2];
	auto strip = [&](int turn, double s) {
		return (s_h[turn]>0) ? std::min(K-1, static_cast<size_t>((s-s_lo[turn])/s_h[turn])) : 0;
	};
	for (int turn=0; turn<2; ++turn)
	{
		auto across = [&](size_t p) {return turn ? -P[p].u : P[p].v;};
		double s_hi = -std::numeric_limits<double>::infinity();
		s_lo[turn] = std::numeric_limits<double>::infinity();
		for (const Seg& s : S)
		{
			s_lo[turn] = std::min(s_lo[turn], std::min(across(s.a), across(s.b)));
			s_hi = std::max(s_hi, std::max(across(s.a), across(s.b)));
		}
		s_h[turn] = (s_hi-s_lo[turn])/K;
		strips[turn].resize(K);
		for (size_t s=0; s<S.size(); ++s)
		{
			double a = across(S[s].a), b = across(S[s].b);
			for (size_t k=strip(turn, std::min(a, b)); k<=strip(turn, std::max(a, b)); ++k)
				strips[turn][k].push_back(s);
		}
	}

	// the winding number on both sides of each piece: from its midpoint along +u (+v for a piece
	// mostly along u, by turning all points by -90 degree, so that the ray never runs along a piece
	// whose ends are off its line by rounding), counting the other pieces it crosses
	std::vector<Edge> B;
	for (size_t s=0; s<S.size(); ++s)
	{
		bool turn = (std::fabs(P[S[s].b].v-P[S[s].a].v)<std::fabs(P[S[s].b].u-P[S[s].a].u));
		auto pos = [&](size_t p) {return turn ? std::make_pair(P[p].v, -P[p].u) : std::make_pair(P[p].u, P[p].v);};
		std::pair<double, double> a = pos(S[s].a), b = pos(S[s].b);
		double mu = 0.5*(a.first+b.first), mv = 0.5*(a.second+b.second);
		int w = 0;
		for (size_t t : strips[turn][strip(turn, mv)])
		{
			if (t==s)
				continue;
			std::pair<double, double> p = pos(S[t].a), q = pos(S[t].b);
			if ((p.second<=mv)==(q.second<=mv))
				continue;
			if (p.first+(mv-p.second)*(q.first-p.first)/(q.second-p.second)>mu)
				w += (q.second>p.second) ? S[t].w : -S[t].w;
		}
		// the side towards -u crosses the piece itself: left of it if the piece goes towards +v
		bool up = (b.second>a.second);
		int wl = up ? w+S[s].w : w, wr = up ? w : w-S[s].w;
		if ((wl!=0)==(wr!=0))
			continue;
		if (wl!=0)
			B.push_back({S[s].a, S[s].b});
		else
			B.push_back({S[s].b, S[s].a});
	}
	return B;
}

// the loops along the boundary B, the filled side on the left: at each point on along the first edge
// clockwise from the one we came by, so that parts touching at a point stay apart
std::vector<std::vector<size_t>> TraceLoops(const std::vector<PPt>& P, const std::vector<Edge>& B)
{
	std::vector<std::vector<size_t>> out(P.size());
	for (size_t e=0; e<B.size(); ++e)
		out[B[e].from].push_back(e);
	std::vector<bool> used(B.size(), false);
	std::vector<std::vector<size_t>> loops;
	for (size_t e0=0; e0<B.size(); ++e0)
	{
		if (used[e0])
			continue;
		std::vector<size_t> L;
		size_t e = e0;
		while (!used[e])
		{
			used[e] = true;
			L.push_back(B[e].from);
			size_t v = B[e].to;
			double back = std::atan2(P[B[e].from].v-P[v].v, P[B[e].from].u-P[v].u);
			double best = 10;
			for (size_t f : out[v])
			{
				double d = back - std::atan2(P[B[f].to].v-P[v].v, P[B[f].to].u-P[v].u);
				while (d<=0)
					d += 2*M_PI;
				while (d>2*M_PI)
					d -= 2*M_PI;
				if (d<best)
				{
					best = d;
					e = f;
				}
			}
		}
		if ((L.size()>2) && (LoopArea2(P, L)!=0))
			loops.push_back(L);
	}
	return loops;
}

// The loops around the points of non-zero winding number of the closed ring P, which may touch
// or cross itself: counter-clockwise around an outline, clockwise around a hole, as indices into
// P, which gains the points where edges cross. The edges are split where they meet or where a
// point comes closer than eps, and points closer than eps are one; a piece is kept if the
// winding number is zero on exactly one side of it, which drops spikes and bridges and the edges
// inside parts covered more than once.
std::vector<std::vector<size_t>> RegionLoops(std::vector<PPt>& P, double eps)
{
	size_t n = P.size();
	std::vector<std::vector<size_t>> cut(n);
	CutAtCrossings(P, n, cut);
	CutAtClosePoints(P, n, eps, cut);
	std::vector<size_t> id = MergePoints(P, eps);
	return TraceLoops(P, Boundary(P, Pieces(P, n, cut, id)));
}

// the segment from the hole point m to the point v runs inside the polygon: into the filled side
// at both ends (m: index k of hole H, v: index j of ring R), meeting no edge of the loops and
// passing no point closer than eps
bool CanBridge(const std::vector<PPt>& P, const std::vector<size_t>& R, size_t j, const std::vector<size_t>& H, size_t k,
               const std::vector<std::vector<size_t>>& loops, double eps)
{
	const PPt &V = P[R[j]], &M = P[H[k]];
	const PPt &vn = P[R[(j+1)%R.size()]], &vp = P[R[(j+R.size()-1)%R.size()]];
	const PPt &mn = P[H[(k+1)%H.size()]], &mp = P[H[(k+H.size()-1)%H.size()]];
	// touching at a point: a side of the hole there runs into the ring's filled side, so that the
	// ring is around the hole, not an island in it
	if (SamePos(V, M))
		return InSector(vn.u-V.u, vn.v-V.v, vp.u-V.u, vp.v-V.v, mn.u-M.u, mn.v-M.v) ||
		       InSector(vn.u-V.u, vn.v-V.v, vp.u-V.u, vp.v-V.v, mp.u-M.u, mp.v-M.v);
	if (!InSector(vn.u-V.u, vn.v-V.v, vp.u-V.u, vp.v-V.v, M.u-V.u, M.v-V.v))
		return false;
	if (!InSector(mn.u-M.u, mn.v-M.v, mp.u-M.u, mp.v-M.v, V.u-M.u, V.v-M.v))
		return false;
	for (const std::vector<size_t>& L : loops)
		for (size_t i=0; i<L.size(); ++i)
		{
			const PPt &p = P[L[i]], &q = P[L[(i+1)%L.size()]];
			if (NearSegment(M, V, p, eps) && !SamePos(p, M) && !SamePos(p, V))
				return false;
			if (!SegmentsMeet(M, V, p, q))
				continue;
			// an edge at m or v only meets the bridge there, unless it runs along it
			bool at_end = SamePos(p, M) || SamePos(p, V) || SamePos(q, M) || SamePos(q, V);
			if (!at_end)
				return false;
			const PPt& o = (SamePos(p, M) || SamePos(p, V)) ? q : p;
			if ((Orient2(M, V, o)==0) && OnSegment(M, V, o))
				return false;
		}
	return true;
}

// the holes joined to the outlines by a bridge each, a hole point to a visible point
// of an outline (or of a hole joined before): one loop per outline; bridged is false if a hole found
// no bridge, which is filled then
std::vector<std::vector<size_t>> BridgeHoles(const std::vector<PPt>& P, const std::vector<std::vector<size_t>>& loops,
                                             double eps, bool& bridged)
{
	bridged = true;
	std::vector<std::vector<size_t>> rings, holes;
	for (const std::vector<size_t>& L : loops)
		(LoopArea2(P, L)>0 ? rings : holes).push_back(L);
	if (holes.empty() || rings.empty())
		return rings;
	// the holes reaching furthest along u first: from there towards +u lies an outline or a hole
	// joined before, so that a point to bridge to is always in sight (a hole may see no outline,
	// only other holes)
	auto umax = [&P](const std::vector<size_t>& H) {
		double m = P[H[0]].u;
		for (size_t i : H)
			m = std::max(m, P[i].u);
		return m;
	};
	std::sort(holes.begin(), holes.end(), [&](const std::vector<size_t>& a, const std::vector<size_t>& b) {
		return umax(a)>umax(b);
	});
	// the edges a bridge must not meet: those of the loops, and the bridges made before
	std::vector<std::vector<size_t>> obstacles = loops;
	for (const std::vector<size_t>& H : holes)
	{
		std::vector<size_t> K(H.size());
		std::iota(K.begin(), K.end(), 0);
		std::sort(K.begin(), K.end(), [&](size_t a, size_t b) {return P[H[a]].u>P[H[b]].u;});
		bool joined = false;
		for (size_t k : K)
		{
			const PPt& M = P[H[k]];
			std::vector<std::pair<double, std::pair<size_t, size_t>>> cand;
			for (size_t r=0; r<rings.size(); ++r)
				for (size_t j=0; j<rings[r].size(); ++j)
				{
					const PPt& V = P[rings[r][j]];
					cand.push_back({(V.u-M.u)*(V.u-M.u)+(V.v-M.v)*(V.v-M.v), {r, j}});
				}
			// nearest first, from a heap: most often the first one will do
			std::make_heap(cand.begin(), cand.end(), std::greater<>());
			for (; !cand.empty(); cand.pop_back())
			{
				std::pop_heap(cand.begin(), cand.end(), std::greater<>());
				const auto& c = cand.back();
				std::vector<size_t>& R = rings[c.second.first];
				size_t j = c.second.second;
				if (!CanBridge(P, R, j, H, k, obstacles, eps))
					continue;
				obstacles.push_back({R[j], H[k]});
				std::vector<size_t> joined_ring(R.begin(), R.begin()+j+1);
				for (size_t i=0; i<=H.size(); ++i)
					joined_ring.push_back(H[(k+i)%H.size()]);
				joined_ring.insert(joined_ring.end(), R.begin()+j, R.end());
				R.swap(joined_ring);
				joined = true;
				break;
			}
			if (joined)
				break;
		}
		if (!joined)
			bridged = false;
	}
	return rings;
}

// The counter-clockwise loop L while it is ear clipped: its nodes (positions in L) linked along
// it, and the candidates, the nodes the ear test looks at: those not clearly convex, and those at
// a position used twice. If points of the loop lie in an ear, the one nearest its tip is not
// convex, so the ear test needs no other.
struct EarRing
{
	const std::vector<PPt>& P;
	const std::vector<size_t>& L;
	double eps;
	size_t size;
	std::vector<size_t> prv, nxt, cand, at;   // at: index in cand, or none
	std::vector<bool> twin;
	static constexpr size_t none = static_cast<size_t>(-1);

	EarRing(const std::vector<PPt>& P_, const std::vector<size_t>& L_, double eps_)
	    : P(P_), L(L_), eps(eps_), size(L_.size()), prv(size), nxt(size), at(size, none), twin(size, false)
	{
		std::vector<size_t> S(size);
		for (size_t i=0; i<size; ++i)
		{
			prv[i] = (i+size-1)%size;
			nxt[i] = (i+1)%size;
			S[i] = i;
		}
		std::sort(S.begin(), S.end(), [this](size_t a, size_t b) {
			return (Pt(a).u<Pt(b).u) || ((Pt(a).u==Pt(b).u) && (Pt(a).v<Pt(b).v));
		});
		for (size_t x=1; x<size; ++x)
			if (SamePos(Pt(S[x]), Pt(S[x-1])))
				twin[S[x]] = twin[S[x-1]] = true;
		for (size_t i=0; i<size; ++i)
			Update(i);
	}
	const PPt& Pt(size_t i) const {return P[L[i]];}
	// the turn at i within eps of straight
	bool Straight(size_t i) const
	{
		const PPt &a = Pt(prv[i]), &b = Pt(i), &c = Pt(nxt[i]);
		return std::fabs(Orient2(a, b, c))<=eps*std::hypot(c.u-a.u, c.v-a.v);
	}
	// a candidate or not, after its neighbours changed; clearly convex: by more than the ear test's eps
	void Update(size_t i)
	{
		const PPt &a = Pt(prv[i]), &b = Pt(i), &c = Pt(nxt[i]);
		bool is = twin[i] || (Orient2(a, b, c)<=2*eps*std::hypot(c.u-a.u, c.v-a.v));
		if (is && (at[i]==none))
		{
			at[i] = cand.size();
			cand.push_back(i);
		}
		else if (!is && (at[i]!=none))
			Drop(i);
	}
	void Drop(size_t i)
	{
		cand[at[i]] = cand.back();
		at[cand.back()] = at[i];
		cand.pop_back();
		at[i] = none;
	}
	void Remove(size_t i)
	{
		if (at[i]!=none)
			Drop(i);
		nxt[prv[i]] = nxt[i];
		prv[nxt[i]] = prv[i];
		--size;
		Update(prv[i]);
		Update(nxt[i]);
	}

	// is i an ear: convex, and no other point inside its triangle or closer than eps to it; a point
	// at one of its corners (the twin of a point used twice) instead must not have an edge pointing
	// into the angle of the triangle there
	bool IsEar(size_t i) const
	{
		size_t ip = prv[i], in = nxt[i];
		const PPt* C[3] = {&Pt(ip), &Pt(i), &Pt(in)};
		if (Orient2(*C[0], *C[1], *C[2])<=0)
			return false;
		// Orient2() of a point eps outside a side: so that rounding lets no point on a side pass
		double tol[3];
		for (int c=0; c<3; ++c)
			tol[c] = -eps*std::hypot(C[(c+1)%3]->u-C[c]->u, C[(c+1)%3]->v-C[c]->v);
		for (size_t j : cand)
		{
			if ((j==i) || (j==ip) || (j==in))
				continue;
			const PPt& Q = Pt(j);
			int twin_of = -1;
			for (int c=0; c<3; ++c)
				if (SamePos(Q, *C[c]))
					twin_of = c;
			if (twin_of<0)
			{
				if ((Orient2(*C[0], *C[1], Q)>=tol[0]) && (Orient2(*C[1], *C[2], Q)>=tol[1]) && (Orient2(*C[2], *C[0], Q)>=tol[2]))
					return false;
				continue;
			}
			// the angle of the triangle at that corner, counter-clockwise from one side to the other
			const PPt &X = *C[twin_of], &A = *C[(twin_of+1)%3], &Bc = *C[(twin_of+2)%3];
			for (size_t nb : {prv[j], nxt[j]})
			{
				double du = Pt(nb).u-X.u, dv = Pt(nb).v-X.v;
				if (((du!=0) || (dv!=0)) && InSector(A.u-X.u, A.v-X.v, Bc.u-X.u, Bc.v-X.v, du, dv))
					return false;
			}
		}
		return true;
	}
};

// triangles of the counter-clockwise loop L by ear clipping, as indices into P; false if no ear was
// left and the rest closed with a fan, which may not follow the loop
bool EarClip(const std::vector<PPt>& P, const std::vector<size_t>& L, std::vector<size_t>& tris, double eps)
{
	if (L.size()<3)
		return true;
	EarRing R(P, L, eps);
	size_t i = 0, tried = 0;
	while (R.size>3)
	{
		if (tried>=R.size)
		{
			// no ear in a whole round: clip a point on a straight part, closer than eps to the line of
			// its neighbours, as a flat triangle that keeps the triangles around it joined (drop it if
			// it is there twice in a row); else (a polygon too small for its distance from the origin,
			// whose coordinates keep too few digits of it) close with a fan
			bool dropped = false;
			for (size_t k=0; (k<R.size) && !dropped; ++k)
			{
				size_t a = R.prv[i], c = R.nxt[i];
				if (!R.Straight(i))
				{
					i = c;
					continue;
				}
				if (!SamePos(R.Pt(a), R.Pt(i)) && !SamePos(R.Pt(i), R.Pt(c)) && !SamePos(R.Pt(a), R.Pt(c)))
					tris.insert(tris.end(), {L[a], L[i], L[c]});
				R.Remove(i);
				i = a;
				dropped = true;
			}
			if (!dropped)
			{
				for (size_t j=R.nxt[i]; R.nxt[j]!=i; j=R.nxt[j])
					tris.insert(tris.end(), {L[i], L[j], L[R.nxt[j]]});
				return false;
			}
			tried = 0;
			continue;
		}
		if (R.IsEar(i))
		{
			tris.insert(tris.end(), {L[R.prv[i]], L[i], L[R.nxt[i]]});
			// the neighbours changed: on with the one before
			size_t before = R.prv[i];
			R.Remove(i);
			i = before;
			tried = 0;
		}
		else
		{
			i = R.nxt[i];
			++tried;
		}
	}
	tris.insert(tris.end(), {L[R.prv[i]], L[i], L[R.nxt[i]]});
	return true;
}
}

bool CSTriangles::PolygonRegion(std::vector<double>& u, std::vector<double>& v, std::vector<double>& w,
                                std::vector<std::vector<size_t>>& loops, std::vector<size_t>& tris,
                                const std::string& what)
{
	loops.clear();
	tris.clear();
	// the ring without repeated points (also a closing one)
	std::vector<size_t> ring;
	for (size_t i=0; i<u.size(); ++i)
		if (ring.empty() || (u[i]!=u[ring.back()]) || (v[i]!=v[ring.back()]))
			ring.push_back(i);
	while ((ring.size()>1) && (u[ring.front()]==u[ring.back()]) && (v[ring.front()]==v[ring.back()]))
		ring.pop_back();
	size_t n = ring.size();
	if (n<3)
		return false;
	std::vector<PPt> P(n);
	double umin = u[ring[0]], umax = umin, vmin = v[ring[0]], vmax = vmin;
	for (size_t i=0; i<n; ++i)
	{
		P[i] = {u[ring[i]], v[ring[i]], w[ring[i]]};
		umin = std::min(umin, P[i].u); umax = std::max(umax, P[i].u);
		vmin = std::min(vmin, P[i].v); vmax = std::max(vmax, P[i].v);
	}
	// points closer than this are one, and a point this close to an edge is on it: 1e-12 of the size,
	// more far from the origin, where already the coordinates are rounded coarser
	double big = std::max(std::max(-umin, umax), std::max(-vmin, vmax));
	double eps = std::max(1e-12*std::max(umax-umin, vmax-vmin), 64*std::numeric_limits<double>::epsilon()*big);

	std::vector<std::vector<size_t>> L;
	std::vector<size_t> T;
	bool bridged = true, clipped = true;
	if (RingIsSimple(P, eps))
	{
		L.resize(1);
		L[0].resize(n);
		std::iota(L[0].begin(), L[0].end(), 0);
		double area2 = LoopArea2(P, L[0]);
		if (area2==0)
			return false;
		if (area2<0)
			std::reverse(L[0].begin(), L[0].end());
		clipped = EarClip(P, L[0], T, eps);
	}
	else
	{
		// touching or crossing edges
		L = RegionLoops(P, eps);
		for (const std::vector<size_t>& R : BridgeHoles(P, L, eps, bridged))
			clipped = EarClip(P, R, T, eps) && clipped;
	}
	if (!bridged)
		std::cerr << what << ": Warning, a hole found no bridge to its outline and is filled" << std::endl;
	if (!clipped)
		std::cerr << what << ": Warning, no ear left, the rest closed with a fan that may not follow the "
		             "outline" << std::endl;
	if (T.empty())
		return false;

	// back to indices into u, v, w, which gain the points where edges cross that are used
	const size_t none = static_cast<size_t>(-1);
	std::vector<size_t> to(P.size(), none);
	auto index = [&](size_t i) {
		if (to[i]==none)
		{
			if (i<n)
				to[i] = ring[i];
			else
			{
				to[i] = u.size();
				u.push_back(P[i].u);
				v.push_back(P[i].v);
				w.push_back(P[i].w);
			}
		}
		return to[i];
	};
	for (std::vector<size_t>& R : L)
		for (size_t& i : R)
			i = index(i);
	loops.swap(L);
	for (size_t i : T)
		tris.push_back(index(i));
	return true;
}

bool CSTriangles::AddPolygon(const std::vector<unsigned int>& ring, const double normal[3], const std::string& what)
{
	// in the plane of the two axes other than the one the normal is largest along: a projection along
	// an axis is an affine map of a planar polygon, so its triangles are those of the polygon, and
	// along this axis it keeps at least 1/sqrt(3) of the area; both coordinates are copied exactly
	int k = 0;
	for (int m=1; m<3; ++m)
		if (std::fabs(normal[m])>std::fabs(normal[k]))
			k = m;
	int u = (k+1)%3, v = (k+2)%3;
	size_t n = ring.size();
	if (n==3)
	{
		// a triangle (as most faces of a polyhedron from a file) is itself, turned along the normal
		const double *a = &m_Vertices[3*ring[0]], *b = &m_Vertices[3*ring[1]], *c = &m_Vertices[3*ring[2]];
		double o = (b[u]-a[u])*(c[v]-a[v]) - (b[v]-a[v])*(c[u]-a[u]);
		if (o==0)
			return false;
		if ((o>0)==(normal[k]>0))
			AddTriangle(ring[0], ring[1], ring[2]);
		else
			AddTriangle(ring[0], ring[2], ring[1]);
		return true;
	}
	std::vector<double> pu(n), pv(n), pw(n);
	for (size_t i=0; i<n; ++i)
	{
		pu[i] = m_Vertices[3*ring[i]+u];
		pv[i] = m_Vertices[3*ring[i]+v];
		pw[i] = m_Vertices[3*ring[i]+k];
	}
	std::vector<std::vector<size_t>> loops;
	std::vector<size_t> tris;
	if (!PolygonRegion(pu, pv, pw, loops, tris, what))
		return false;
	// the points where edges cross become vertices when a triangle uses them
	std::vector<unsigned int> vid(pu.size(), 0);
	std::vector<bool> has(pu.size(), false);
	for (size_t i=0; i<n; ++i)
	{
		vid[i] = ring[i];
		has[i] = true;
	}
	size_t first_tri = GetNumTriangles();
	for (size_t t=0; t<tris.size(); t+=3)
	{
		for (size_t c=0; c<3; ++c)
		{
			size_t i = tris[t+c];
			if (has[i])
				continue;
			double p[3];
			p[u] = pu[i];
			p[v] = pv[i];
			p[k] = pw[i];
			vid[i] = AddVertex(p);
			has[i] = true;
		}
		AddTriangle(vid[tris[t]], vid[tris[t+1]], vid[tris[t+2]]);
	}
	// counter-clockwise in (u, v): the normals point along +k
	if (normal[k]<0)
		Flip(first_tri);
	return true;
}

void CSTriangles::Flip(size_t first_triangle)
{
	for (size_t t=first_triangle; t<GetNumTriangles(); ++t)
		std::swap(m_Triangles[3*t+1], m_Triangles[3*t+2]);
}

namespace
{
// six times the signed volume of the tetrahedron from o to the triangle t
double VolumeTerm(const std::vector<double>& V, const std::vector<unsigned int>& T, size_t t, const double* o)
{
	const double *a = &V[3*T[3*t]], *b = &V[3*T[3*t+1]], *c = &V[3*T[3*t+2]];
	double p[3] = {a[0]-o[0], a[1]-o[1], a[2]-o[2]};
	double q[3] = {b[0]-o[0], b[1]-o[1], b[2]-o[2]};
	double r[3] = {c[0]-o[0], c[1]-o[1], c[2]-o[2]};
	return p[0]*(q[1]*r[2]-q[2]*r[1]) + p[1]*(q[2]*r[0]-q[0]*r[2]) + p[2]*(q[0]*r[1]-q[1]*r[0]);
}
}

void CSTriangles::OrientOutwards(size_t first_triangle,
                                 const std::function<void(const double* c, const double* n, bool& front, bool& back)>& side)
{
	// make the orientation consistent across shared edges (walking from triangle to triangle), then
	// turn every connected part as side() says, else outwards by its signed volume
	size_t nt = GetNumTriangles();
	if (first_triangle>=nt)
		return;
	std::map<std::pair<unsigned int,unsigned int>, std::vector<size_t> > edges;
	for (size_t t=first_triangle; t<nt; ++t)
		for (int e=0; e<3; ++e)
		{
			unsigned int a = m_Triangles[3*t+e], b = m_Triangles[3*t+(e+1)%3];
			edges[std::make_pair(std::min(a,b), std::max(a,b))].push_back(t);
		}
	auto has_directed = [this](size_t t, unsigned int a, unsigned int b) {
		for (int e=0; e<3; ++e)
			if ((m_Triangles[3*t+e]==a) && (m_Triangles[3*t+(e+1)%3]==b))
				return true;
		return false;
	};
	std::vector<int> part(nt-first_triangle, -1);
	std::vector<unsigned int> ref;   // a vertex of every part
	int nparts = 0;
	for (size_t seed=first_triangle; seed<nt; ++seed)
	{
		if (part[seed-first_triangle]>=0)
			continue;
		std::vector<size_t> todo(1, seed);
		part[seed-first_triangle] = nparts;
		ref.push_back(m_Triangles[3*seed]);
		while (!todo.empty())
		{
			size_t t = todo.back();
			todo.pop_back();
			for (int e=0; e<3; ++e)
			{
				unsigned int a = m_Triangles[3*t+e], b = m_Triangles[3*t+(e+1)%3];
				const std::vector<size_t>& nb = edges[std::make_pair(std::min(a,b), std::max(a,b))];
				if (nb.size()!=2)
					continue;      // a border or a non-manifold edge: no orientation across it
				size_t s = (nb[0]==t) ? nb[1] : nb[0];
				if (part[s-first_triangle]>=0)
					continue;
				if (has_directed(s, a, b))  // the same direction: s is the other way round
					std::swap(m_Triangles[3*s+1], m_Triangles[3*s+2]);
				part[s-first_triangle] = nparts;
				todo.push_back(s);
			}
		}
		++nparts;
	}
	// the volume of every part about a vertex of its own (about the origin, the terms of a small part
	// far from it cancel to rounding errors), and its largest triangle, where side() is asked
	auto normal = [this](size_t t, double n[3]) {
		const double *a = &m_Vertices[3*m_Triangles[3*t]], *b = &m_Vertices[3*m_Triangles[3*t+1]];
		const double *c = &m_Vertices[3*m_Triangles[3*t+2]];
		double u[3] = {b[0]-a[0], b[1]-a[1], b[2]-a[2]}, v[3] = {c[0]-a[0], c[1]-a[1], c[2]-a[2]};
		n[0] = u[1]*v[2]-u[2]*v[1];
		n[1] = u[2]*v[0]-u[0]*v[2];
		n[2] = u[0]*v[1]-u[1]*v[0];
	};
	std::vector<double> vol(nparts, 0.0), area2(nparts, 0.0);
	std::vector<size_t> largest(nparts, first_triangle);
	for (size_t t=first_triangle; t<nt; ++t)
	{
		int k = part[t-first_triangle];
		vol[k] += VolumeTerm(m_Vertices, m_Triangles, t, &m_Vertices[3*ref[k]]);
		if (side)
		{
			double n[3];
			normal(t, n);
			double a2 = n[0]*n[0]+n[1]*n[1]+n[2]*n[2];
			if (a2>area2[k])
			{
				area2[k] = a2;
				largest[k] = t;
			}
		}
	}
	std::vector<bool> flip(nparts), remove(nparts, false);
	for (int k=0; k<nparts; ++k)
	{
		bool front = false, back = false;   // the inside lies there
		if (side && (area2[k]>0))
		{
			size_t t = largest[k];
			double c[3], n[3], len = std::sqrt(area2[k]);
			normal(t, n);
			// off the centre, which may lie on an edge of a second face at the same place
			for (int m=0; m<3; ++m)
			{
				c[m] = 0.2347*m_Vertices[3*m_Triangles[3*t]+m] + 0.3419*m_Vertices[3*m_Triangles[3*t+1]+m] + 0.4234*m_Vertices[3*m_Triangles[3*t+2]+m];
				n[m] /= len;
			}
			side(c, n, front, back);
			// flat: no volume next to the cube of its size
			remove[k] = front && back && (std::fabs(vol[k])<=1e-6*std::pow(area2[k], 0.75));
		}
		flip[k] = (front!=back) ? front : (vol[k]<0);
	}
	size_t kept = first_triangle;
	for (size_t t=first_triangle; t<nt; ++t)
	{
		int k = part[t-first_triangle];
		if (remove[k])
			continue;
		unsigned int a = m_Triangles[3*t], b = m_Triangles[3*t+1], c = m_Triangles[3*t+2];
		m_Triangles[3*kept] = a;
		m_Triangles[3*kept+1] = flip[k] ? c : b;
		m_Triangles[3*kept+2] = flip[k] ? b : c;
		++kept;
	}
	m_Triangles.resize(3*kept);
}

double CSTriangles::Volume(size_t first_triangle) const
{
	size_t nt = GetNumTriangles();
	if (first_triangle>=nt)
		return 0;
	// about a vertex of the triangles: about the origin, the terms of a small body far from it cancel to
	// rounding errors
	const double* o = &m_Vertices[3*m_Triangles[3*first_triangle]];
	double vol = 0;
	for (size_t t=first_triangle; t<nt; ++t)
		vol += VolumeTerm(m_Vertices, m_Triangles, t, o);
	return vol/6;
}

void CSTriangles::Transform(CSTransform* transform, size_t first_vertex, size_t first_triangle)
{
	if (transform==NULL)
		return;
	auto apply = [transform](std::vector<double>& points, size_t first) {
		for (size_t i=first; i<points.size()/3; ++i)
		{
			double in[3] = {points[3*i], points[3*i+1], points[3*i+2]};
			transform->Transform(in, &points[3*i]);
		}
	};
	apply(m_Vertices, first_vertex);
	apply(m_LineVertices, 0);
	apply(m_Points, 0);
	const double* M = transform->GetMatrix();
	double det = M[0]*(M[5]*M[10]-M[6]*M[9]) - M[1]*(M[4]*M[10]-M[6]*M[8]) + M[2]*(M[4]*M[9]-M[5]*M[8]);
	if (det<0)
		Flip(first_triangle);
}

unsigned int CSTriangles::ArcSegments(double angle, double radius, double tol)
{
	angle = std::fabs(angle);
	double n = std::max(1.0, std::ceil(16*angle/(2*M_PI) - 1e-9));
	if ((radius>0) && (tol>0) && (tol<radius))
	{
		// the chord of an arc of dphi deviates from it by radius*(1-cos(dphi/2))
		const double least = angle/(2*std::acos(1 - tol/radius)) - 1e-9;
		while ((n<least) && (2*n<=4096))      // a sphere, with half as many rings, stays below 17 M triangles
			n *= 2;
	}
	return (unsigned int)n;
}

bool CSTriangles::FullTurn(double da)
{
	return da>=2*M_PI*(1-1e-12);
}

int CSTriangles::AddBox(const double start[3], const double stop[3])
{
	double lo[3], hi[3];
	int dim = 0, flat = -1;
	for (int n=0; n<3; ++n)
	{
		lo[n] = std::min(start[n], stop[n]);
		hi[n] = std::max(start[n], stop[n]);
		if (hi[n]>lo[n])
			++dim;
		else
			flat = n;
	}
	if (dim==3)
	{
		unsigned int v[8];
		for (int i=0; i<8; ++i)
			v[i] = AddVertex((i&1) ? hi[0] : lo[0], (i&2) ? hi[1] : lo[1], (i&4) ? hi[2] : lo[2]);
		// counter-clockwise around +n at the upper end of axis n, the other way round at the lower end:
		// outwards
		for (int n=0; n<3; ++n)
		{
			int a = 1<<((n+1)%3), b = 1<<((n+2)%3), up = 1<<n;
			AddQuad(v[up], v[up+a], v[up+a+b], v[up+b]);
			AddQuad(v[0], v[b], v[a+b], v[a]);
		}
		return 3;
	}
	if (dim==2)
	{
		int a = (flat+1)%3, b = (flat+2)%3;
		double ca[4] = {lo[a], hi[a], hi[a], lo[a]};
		double cb[4] = {lo[b], lo[b], hi[b], hi[b]};
		unsigned int q[4];
		for (int i=0; i<4; ++i)
		{
			double p[3];
			p[flat] = lo[flat];
			p[a] = ca[i];
			p[b] = cb[i];
			q[i] = AddVertex(p);
		}
		AddQuad(q[0], q[1], q[2], q[3]);     // counter-clockwise in (a, b): the normal along +flat
		return 2;
	}
	AddPath({lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]});
	return 0;
}

int CSTriangles::AddCylindricalBox(const double start[3], const double stop[3], double tol)
{
	double r0 = std::max(0.0, std::min(start[0], stop[0])), r1 = std::max(0.0, std::max(start[0], stop[0]));
	double a0 = std::min(start[1], stop[1]), a1 = std::max(start[1], stop[1]);
	double z[2] = {std::min(start[2], stop[2]), std::max(start[2], stop[2])};
	double da = a1-a0;
	bool full = FullTurn(da);
	if (full)
	{
		a0 = 0;      // see ArcSegments()
		da = 2*M_PI;
	}
	bool dr = r1>r0, dz = z[1]>z[0], has_a = (da>0) && (r1>0);
	int dim = (dr ? 1 : 0) + (dz ? 1 : 0) + (has_a ? 1 : 0);
	unsigned int na = has_a ? ArcSegments(da, r1, tol) : 1;
	if (dim<2)
	{
		// a line along r, along an arc or along z, or a point
		std::vector<double> line;
		for (unsigned int j=0; j<=na; ++j)
		{
			const double a = a0 + da*(full ? j%na : j)/na, r = j ? r1 : r0;
			line.insert(line.end(), {r*cos(a), r*sin(a), z[j ? 1 : 0]});
		}
		AddPath(line);
		return 0;
	}
	size_t nalpha = full ? na : na+1;          // vertices along alpha
	std::vector<double> alpha(nalpha);
	for (size_t j=0; j<nalpha; ++j)
		alpha[j] = a0 + da*j/na;
	size_t a_end = full ? nalpha : nalpha-1;    // segments along alpha

	// the vertex lattice [ir][ia][iz]; on the axis (r0 = 0) one vertex per z
	std::vector<unsigned int> V(2*nalpha*2);
	auto id = [&](int ir, size_t ia, int iz) -> unsigned int& {return V[(ir*nalpha+ia)*2+iz];};
	for (int iz=0; iz<2; ++iz)
	{
		if (!dz && iz==1)
		{
			for (size_t ia=0; ia<nalpha; ++ia)
				for (int ir=0; ir<2; ++ir)
					id(ir,ia,1) = id(ir,ia,0);
			continue;
		}
		unsigned int axis_v = (r0==0) ? AddVertex(0, 0, z[iz]) : 0;
		for (size_t ia=0; ia<nalpha; ++ia)
		{
			id(0,ia,iz) = (r0==0) ? axis_v : AddVertex(r0*cos(alpha[ia]), r0*sin(alpha[ia]), z[iz]);
			id(1,ia,iz) = dr ? AddVertex(r1*cos(alpha[ia]), r1*sin(alpha[ia]), z[iz]) : id(0,ia,iz);
		}
	}
	if (dim==3)
	{
		for (size_t ia=0; ia<a_end; ++ia)
		{
			size_t ia1 = (ia+1)%nalpha;
			AddQuad(id(1,ia,0), id(1,ia1,0), id(1,ia1,1), id(1,ia,1));     // outer
			if (r0>0)
				AddQuad(id(0,ia,0), id(0,ia,1), id(0,ia1,1), id(0,ia1,0)); // inner
			AddQuad(id(0,ia,0), id(0,ia1,0), id(1,ia1,0), id(1,ia,0));     // bottom
			AddQuad(id(0,ia,1), id(1,ia,1), id(1,ia1,1), id(0,ia1,1));     // top
		}
		if (!full)
		{
			size_t l = nalpha-1;
			AddQuad(id(0,0,0), id(1,0,0), id(1,0,1), id(0,0,1));
			AddQuad(id(0,l,0), id(0,l,1), id(1,l,1), id(1,l,0));
		}
		return 3;
	}
	if (!dz)            // an annular sector in the plane z
		for (size_t ia=0; ia<a_end; ++ia)
			AddQuad(id(0,ia,0), id(1,ia,0), id(1,(ia+1)%nalpha,0), id(0,(ia+1)%nalpha,0));
	else if (!has_a)    // a rectangle in the half plane alpha
		AddQuad(id(0,0,0), id(1,0,0), id(1,0,1), id(0,0,1));
	else                // a part of a cylinder wall at r
		for (size_t ia=0; ia<a_end; ++ia)
			AddQuad(id(1,ia,0), id(1,(ia+1)%nalpha,0), id(1,(ia+1)%nalpha,1), id(1,ia,1));
	return 2;
}

int CSTriangles::AddSphere(const double centre[3], double radius, double tol)
{
	if (radius<=0)
		return 0;
	// curved along both directions: half of the tolerance each
	unsigned int nphi = ArcSegments(2*M_PI, radius, tol/2);
	unsigned int nth = ArcSegments(M_PI, radius, tol/2);
	unsigned int north = AddVertex(centre[0], centre[1], centre[2]+radius);
	unsigned int south = AddVertex(centre[0], centre[1], centre[2]-radius);
	std::vector<unsigned int> rings((nth-1)*nphi);
	for (unsigned int i=1; i<nth; ++i)
	{
		double th = M_PI*i/nth;
		for (unsigned int j=0; j<nphi; ++j)
		{
			double phi = 2*M_PI*j/nphi;
			rings[(i-1)*nphi+j] = AddVertex(centre[0]+radius*sin(th)*cos(phi), centre[1]+radius*sin(th)*sin(phi), centre[2]+radius*cos(th));
		}
	}
	// the rings turn counter-clockwise around +z, so the fan at the south pole goes the other way round
	AddFan(north, std::vector<unsigned int>(rings.begin(), rings.begin()+nphi), true);
	AddFan(south, std::vector<unsigned int>(rings.rbegin(), rings.rbegin()+nphi), true);
	AddGrid(rings, nth-1, nphi, false, true);
	return 3;
}

int CSTriangles::AddCylinder(const double p0[3], const double p1[3], double r_in, double r_out, double tol)
{
	double ax[3] = {p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]};
	double len = sqrt(ax[0]*ax[0]+ax[1]*ax[1]+ax[2]*ax[2]);
	if (r_out<=0)
		AddPath({p0[0], p0[1], p0[2], p1[0], p1[1], p1[2]});
	if ((len==0) || (r_out<=0))
		return 0;
	double h[3] = {0, 0, 0};
	h[(std::fabs(ax[0])<0.9*len) ? 0 : 1] = 1;
	double e1[3] = {ax[1]*h[2]-ax[2]*h[1], ax[2]*h[0]-ax[0]*h[2], ax[0]*h[1]-ax[1]*h[0]};
	double n1 = sqrt(e1[0]*e1[0]+e1[1]*e1[1]+e1[2]*e1[2]);
	double e2[3] = {ax[1]*e1[2]-ax[2]*e1[1], ax[2]*e1[0]-ax[0]*e1[2], ax[0]*e1[1]-ax[1]*e1[0]};
	double n2 = sqrt(e2[0]*e2[0]+e2[1]*e2[1]+e2[2]*e2[2]);
	for (int m=0; m<3; ++m)
	{
		e1[m] /= n1;
		e2[m] /= n2;
	}
	unsigned int n = ArcSegments(2*M_PI, r_out, tol);
	// a tube has an inner wall; with r_in==r_out only the wall is left, a sheet
	bool wall = (r_in==r_out), tube = (r_in>0) && !wall;
	std::vector<unsigned int> o0(n), o1(n), i0(n), i1(n);
	for (unsigned int k=0; k<n; ++k)
	{
		double c = cos(2*M_PI*k/n), s = sin(2*M_PI*k/n);
		double d[3] = {c*e1[0]+s*e2[0], c*e1[1]+s*e2[1], c*e1[2]+s*e2[2]};
		o0[k] = AddVertex(p0[0]+r_out*d[0], p0[1]+r_out*d[1], p0[2]+r_out*d[2]);
		o1[k] = AddVertex(p1[0]+r_out*d[0], p1[1]+r_out*d[1], p1[2]+r_out*d[2]);
		if (tube)
		{
			i0[k] = AddVertex(p0[0]+r_in*d[0], p0[1]+r_in*d[1], p0[2]+r_in*d[2]);
			i1[k] = AddVertex(p1[0]+r_in*d[0], p1[1]+r_in*d[1], p1[2]+r_in*d[2]);
		}
	}
	for (unsigned int k=0; k<n; ++k)
	{
		unsigned int k1 = (k+1)%n;
		AddQuad(o0[k], o0[k1], o1[k1], o1[k]);
		if (tube)
		{
			AddQuad(i0[k], i1[k], i1[k1], i0[k1]);
			AddQuad(i0[k], i0[k1], o0[k1], o0[k]);
			AddQuad(i1[k], o1[k], o1[k1], i1[k1]);
		}
	}
	if (wall)
		return 2;
	// the rings turn counter-clockwise around the axis, so the end at p0 goes the other way round
	if (!tube)
	{
		AddFan(AddVertex(p0), std::vector<unsigned int>(o0.rbegin(), o0.rend()), true);
		AddFan(AddVertex(p1), o1, true);
	}
	return 3;
}
