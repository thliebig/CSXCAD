# -*- coding: utf-8 -*-
# cython: language_level=3, embedsignature=True, embedsignature.format=python, annotation_typing=False
#
# Copyright (C) 2015-2025 Thorsten Liebig (Thorsten.Liebig@gmx.de)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Lesser General Public License as published
# by the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Lesser General Public License for more details.
#
# You should have received a copy of the GNU Lesser General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
#
"""
Primitives: the shapes that place a property in space.

A primitive belongs to one property and is usually made by it, e.g.
``metal.AddBox(start, stop)``; constructing one directly,
``CSPrimBox(pset, metal, start=..., stop=...)``, does the same.

Coordinates are in drawing units (``CSRectGrid.SetDeltaUnit``). In a
structure with cylindrical coordinates (``CoordSystem=1``) they are
(r, a, z), with the angle a in radians.

Where primitives of different properties overlap, the higher priority wins;
give overlapping primitives different priorities, for equal ones the result
is not defined.

Examples
--------
>>> from CSXCAD import ContinuousStructure
>>> csx = ContinuousStructure()
>>> metal = csx.AddMetal('metal')
>>> box = metal.AddBox([0, 0, 0], [1, 2, 3], priority=10)
>>> box.GetStop().tolist()
[1.0, 2.0, 3.0]
"""

import numpy as np
import sys
from libcpp.string cimport string
from libcpp cimport bool
from libc.stdint cimport uintptr_t
import weakref
from libcpp.vector cimport vector

cimport CSXCAD.CSPrimitives
from CSXCAD.Utilities import CheckNyDir, GetMultiDirs, CheckVec, _fmt
from CSXCAD import CSRectGrid
from CSXCAD.CSObject cimport CSDestructionCallback, wrapper_destroyed
from CSXCAD.CSObject cimport resolve_owner, PRIMITIVE
from CSXCAD.Utilities import RegisterWrapperFactory


def _dir_name(ny):
    return repr('xyz'[ny]) if 0 <= ny < 3 else str(ny)


cdef _check_parents(ParameterSet pset, CSProperties prop):
    if pset is None or prop is None:
        raise TypeError('a primitive needs a ParameterSet and a property, not None; '
                        'prop.AddBox() and the like give it both')


cdef _discard(CSPrimitives prim):
    # Delete the C++ primitive of a constructor that failed: it is attached
    # to its property from the start, which would keep it in the model.
    cdef _CSPrimitives *ptr = prim.thisptr
    if ptr != NULL:
        prim.thisptr = NULL
        del ptr


PrimitiveType.__doc__ = """
The type of a primitive, one per primitive class, e.g. ``BOX`` for
:class:`CSPrimBox`; ``GetType()`` returns it as an int.
"""


cdef class CSPrimitives:
    """
    Base class of all primitives; it cannot be created itself.

    Every primitive has a priority, an optional transformation and belongs
    to one property.
    """
    _instances = weakref.WeakValueDictionary()
    """ Wrapper per live C++ instance, so that looking the same object up twice
    gives the same wrapper. Weak on purpose: a wrapper nobody holds any more must
    be collectable, otherwise it would keep its owner alive forever. """

    @staticmethod
    def fromType(prim_type, pset, prop, no_init=False, **kw):
        """
        Internal: create a primitive of the given type.

        Parameters
        ----------
        prim_type : int
            The primitive type, e.g. ``PrimitiveType.BOX``.
        pset : ParameterSet
            Parameter set of the new primitive.
        prop : CSProperties
            The property it belongs to.
        no_init : bool
            Create only the Python object, without a C++ object.
        **kw
            The keywords of the primitive's constructor.

        Returns
        -------
        CSPrimitives
            The new primitive.

        Raises
        ------
        ValueError
            For an unknown type.
        NotImplementedError
            For ``USERDEFINED``.
        """
        if no_init and len(kw)!=0:
            raise ValueError('fromType: a primitive created with no_init=True takes no other keywords')
        prim = None
        if prim_type == POINT:
            prim = CSPrimPoint(pset, prop, no_init=no_init, **kw)
        elif prim_type == BOX:
            prim = CSPrimBox(pset, prop, no_init=no_init, **kw)
        elif prim_type == MULTIBOX:
            prim = CSPrimMultiBox(pset, prop, no_init=no_init, **kw)
        elif prim_type == SPHERE:
            prim = CSPrimSphere(pset, prop, no_init=no_init, **kw)
        elif prim_type == SPHERICALSHELL:
            prim = CSPrimSphericalShell(pset, prop, no_init=no_init, **kw)
        elif prim_type == CYLINDER:
            prim = CSPrimCylinder(pset, prop, no_init=no_init, **kw)
        elif prim_type == CYLINDRICALSHELL:
            prim = CSPrimCylindricalShell(pset, prop, no_init=no_init, **kw)
        elif prim_type == POLYGON:
            prim = CSPrimPolygon(pset, prop, no_init=no_init, **kw)
        elif prim_type == LINPOLY:
            prim = CSPrimLinPoly(pset, prop, no_init=no_init, **kw)
        elif prim_type == ROTPOLY:
            prim = CSPrimRotPoly(pset, prop, no_init=no_init, **kw)
        elif prim_type == POLYHEDRON:
            prim = CSPrimPolyhedron(pset, prop, no_init=no_init, **kw)
        elif prim_type == CURVE:
            prim = CSPrimCurve(pset, prop, no_init=no_init, **kw)
        elif prim_type == WIRE:
            prim = CSPrimWire(pset, prop, no_init=no_init, **kw)
        elif prim_type == USERDEFINED:
            raise NotImplementedError('Primitive type "USERDEFINED" not yet implemented!')
        elif prim_type == POLYHEDRONREADER:
            prim = CSPrimPolyhedronReader(pset, prop, no_init=no_init, **kw)
        else:
            raise ValueError(f'fromType: unknown primitive type {prim_type!r}')
        return prim

    @staticmethod
    cdef fromPtr(_CSPrimitives  *ptr):
        if ptr == NULL:
            return None
        cdef CSPrimitives prim
        prim = CSPrimitives._instances.get(<uintptr_t>ptr, None)
        # an entry whose C++ object is already gone must not be handed out: the
        # weak reference only drops it once the wrapper itself dies
        if prim is not None and prim.thisptr != NULL:
            return prim
        prim = CSPrimitives.fromType(ptr.GetType(), None, None, no_init=True)
        prim._SetPtr(ptr)
        return prim

    def __init__(self, ParameterSet pset, CSProperties prop, *, priority: int = 0, no_init: bool = False):
        """
        Set what all primitives have; called by the constructors of the
        primitive classes, the base class itself cannot be created.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the primitive belongs to.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.

        Raises
        ------
        TypeError
            If called for the base class.
        """
        if no_init:
            self.thisptr = NULL
            return

        if self.thisptr == NULL:
            raise TypeError('CSPrimitives is a base class and cannot be created, use a primitive class such as CSPrimBox')

        self._SetPtr(self.thisptr)
        self.SetPriority(priority)

    def __dealloc__(self):
        # The C++ primitive is owned by its property and can outlive this
        # wrapper, so make sure it does not notify a wrapper that is gone.
        if self.thisptr != NULL:
            self.thisptr.SetDestructionCallback(NULL, NULL)

    @staticmethod
    def _from_address(addr):
        """ Wrapper for the C++ instance at `addr`, \sa CSXCAD.Utilities """
        return CSPrimitives.fromPtr(<_CSPrimitives*><uintptr_t>addr)

    cdef _SetPtr(self, _CSPrimitives *ptr):
        if self.thisptr != NULL and self.thisptr != ptr:
            raise RuntimeError('Different C++ class pointer already assigned to python wrapper class!')
        self.thisptr = ptr
        CSPrimitives._instances[<uintptr_t>self.thisptr] = self
        self._owner = resolve_owner(self.thisptr)
        self.thisptr.SetDestructionCallback(<CSDestructionCallback>wrapper_destroyed,
                                           <void*>&self.thisptr)

    cdef _CSPrimitives* _ptr(self) except NULL:
        """ Access the C++ instance, raising if it has already been destroyed.

        The C++ instance is owned by its CSProperties and can be destroyed while this
        wrapper is still referenced from python. \sa wrapper_destroyed
        """
        if self.thisptr == NULL:
            raise RuntimeError('wrapped C++ object of type {} has been deleted'.format(type(self).__name__))
        return self.thisptr

    def __repr__(self):
        return self._repr(True)

    def _repr(self, with_prop):
        """ The repr, with or without the property (in a structure's tree). """
        if self.thisptr == NULL:
            return f'<{type(self).__name__}, deleted>'
        items = self._repr_items() + [f'priority={self.GetPriority()}']
        if self.HasTransform():
            items.append('transform=True')
        if with_prop:
            prop = self.GetProperty()
            if prop is not None:
                items.append(f'property={prop.GetName()!r}')
        return f'{type(self).__name__}({", ".join(items)})'

    def _repr_items(self):
        return []

    def GetCopy(self, CSProperties prop=None) -> CSPrimitives:
        """
        Copy this primitive.

        Parameters
        ----------
        prop : CSProperties, optional
            The property the copy belongs to; the same as this one's if not
            given.

        Returns
        -------
        CSPrimitives
            The copy, of the same class.
        """
        cdef _CSProperties* prop_ptr
        if prop is None:
            prop_ptr = NULL
        else:
            prop_ptr = prop.thisptr
        ptr = self._ptr().GetCopy(prop_ptr)
        return CSPrimitives.fromPtr(ptr)

    copy = GetCopy

    def GetID(self) -> int:
        """
        Get the ID of this primitive, unique within its structure.

        Returns
        -------
        int
            The ID.
        """
        return self._ptr().GetID()

    def GetProperty(self) -> CSProperties:
        """
        Get the property this primitive belongs to.

        Returns
        -------
        CSProperties
            The property, of its own class (e.g. CSPropMetal).
        """
        return self.__GetProperty()

    cdef __GetProperty(self):
        return CSProperties.fromPtr(self._ptr().GetProperty())

    def GetParameterSet(self) -> ParameterSet:
        """
        Get the parameter set of this primitive.

        Returns
        -------
        ParameterSet
            The parameter set.
        """
        return ParameterSet.fromPtr(self._ptr().GetParameterSet())

    def GetType(self) -> int:
        """
        Get the type of this primitive.

        Returns
        -------
        int
            The type, a value of :class:`PrimitiveType` (an IntEnum of
            this module): ``POINT``, ``BOX``, ``MULTIBOX``, ``SPHERE``,
            ``SPHERICALSHELL``, ``CYLINDER``, ``CYLINDRICALSHELL``,
            ``POLYGON``, ``LINPOLY``, ``ROTPOLY``, ``POLYHEDRON``,
            ``CURVE``, ``WIRE``, ``USERDEFINED``, ``POLYHEDRONREADER``.
        """
        return self._ptr().GetType()

    def GetTypeName(self) -> str:
        """
        Get the type of this primitive as a name.

        Returns
        -------
        str
            The name, e.g. ``'Box'`` or ``'Cylinder'``; it is also the XML
            element name.
        """
        return self._ptr().GetTypeName().decode('UTF-8')

    def SetPriority(self, val: int) -> None:
        """
        Set the priority of this primitive.

        Parameters
        ----------
        val : int
            Where primitives overlap, the higher priority wins; give
            overlapping primitives different priorities.
        """
        self._ptr().SetPriority(val)

    def GetPriority(self) -> int:
        """
        Get the priority of this primitive.

        Returns
        -------
        int
            The priority, 0 unless set.
        """
        return self._ptr().GetPriority()

    def GetBoundBox(self) -> npt.NDArray[np.float64]:
        """
        Get the box that encloses this primitive, without its
        transformation.

        Returns
        -------
        numpy.ndarray
            Shape (2, 3): the lower and the upper corner, in drawing units.
        """
        bb = np.zeros([2,3])
        cdef double _bb[6]
        self._ptr().GetBoundBox(_bb)
        for n in range(3):
            bb[0,n] = _bb[2*n]
            bb[1,n] = _bb[2*n+1]
        return bb

    def GetBoundBoxDimension(self) -> int:
        """
        Get the number of axes along which the box of
        :meth:`GetBoundBox` extends.

        Not the dimension of the primitive (see :meth:`GetDimension`):
        a curved sheet, or a diagonal line, spans a box of dimension 3.

        Returns
        -------
        int
            0 to 3, e.g. 2 for a sheet in a plane of the coordinate system.
        """
        return self._ptr().GetBoundBoxDimension()

    def GetDimension(self) -> int:
        """
        Get the dimension of this primitive.

        Returns
        -------
        int
            0 for a point, 1 for a line, 2 for a sheet, 3 for a solid.
        """
        return self._ptr().GetDimension()

    def IsInside(self, coord: Vec3, tol: float = 0) -> bool:
        """
        Check if a coordinate is inside this primitive.

        Parameters
        ----------
        coord : sequence of 3 floats
            The coordinate, in drawing units.
        tol : float
            A coordinate closer to the primitive than this, in drawing units,
            counts as inside.

        Returns
        -------
        bool
            True if inside; the surface counts as inside.
        """
        CheckVec(coord, 'coord')
        cdef double c_coord[3]
        for n in range(3):
            c_coord[n] = coord[n]

        return self._ptr().IsInside(c_coord, tol)

    def GetTriangles(self, tol: float) -> tuple[npt.NDArray[np.float64], npt.NDArray[np.uint32]] | None:
        """
        Get the surface of this primitive as triangles, with its
        transformation applied.

        A solid gives closed surfaces oriented outwards (the normal
        (b-a)x(c-a) of a triangle a, b, c points out of it; a union such as
        a multi box may give several closed surfaces that overlap), a 2D
        primitive an open surface.

        Parameters
        ----------
        tol : float
            The largest distance of a curved surface from its triangles, in
            drawing units, positive; 0 or less gives the fewest segments,
            16 per circle. Their number grows with the size over tol: a
            sphere of radius 1 takes about 10 million triangles at 1e-6.
            An arc gets at most 4096 segments, so a tolerance below about
            1e-6 of the radius may not be met.

        Returns
        -------
        tuple of numpy.ndarray, or None
            The vertices, shape (N, 3), Cartesian, in drawing units, and the
            triangles, shape (M, 3), as indices into the vertices. None if
            the primitive has no surface: a point, a curve, a box with fewer
            than two extents, a primitive of zero size, or a user-defined
            one. Lines and points are given by `GetLines` and `GetPoints`.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> csx = ContinuousStructure()
        >>> box = csx.AddMetal('pec').AddBox([0, 0, 0], [1, 2, 3])
        >>> surface = box.GetTriangles(1e-3)
        >>> if surface is not None:
        ...     verts, tris = surface
        ...     print(tris.shape)
        (12, 3)
        """
        cdef vector[double] vertices
        cdef vector[unsigned int] triangles
        if not self._ptr().GetTriangles(vertices, triangles, tol):
            return None
        verts = np.array(vertices, dtype=np.float64).reshape(-1, 3)
        tris = np.array(triangles, dtype=np.uint32).reshape(-1, 3)
        return verts, tris

    def GetLines(self, tol: float) -> tuple[npt.NDArray[np.float64], npt.NDArray[np.uint32]] | None:
        """
        Get the lines of this primitive as straight segments, with its
        transformation applied.

        These are the parts without a surface: a curve, a wire or a cylinder
        without a radius, a box or a polygon which is a line, and such boxes
        of a multi box. Not the edges of a surface or a solid, and not the
        axis of a wire or cylinder with a radius.

        Parameters
        ----------
        tol : float
            The largest distance of an arc (a box along alpha, a turned
            point) from its segments, in drawing units, as for
            `GetTriangles`. A curve gives straight segments between its
            points, also in cylindrical coordinates.

        Returns
        -------
        tuple of numpy.ndarray, or None
            The vertices, shape (N, 3), Cartesian, in drawing units, and the
            segments, shape (M, 2), as indices into the vertices. None if
            there are none.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> csx = ContinuousStructure()
        >>> curve = csx.AddMetal('pec').AddCurve([[0, 1, 1], [0, 0, 2], [0, 0, 0]])
        >>> lines = curve.GetLines(1e-3)
        >>> if lines is not None:
        ...     verts, segments = lines
        ...     print(segments.tolist())
        [[0, 1], [1, 2]]
        """
        cdef vector[double] vertices
        cdef vector[unsigned int] lines
        if not self._ptr().GetLines(vertices, lines, tol):
            return None
        verts = np.array(vertices, dtype=np.float64).reshape(-1, 3)
        segments = np.array(lines, dtype=np.uint32).reshape(-1, 2)
        return verts, segments

    def GetPoints(self) -> npt.NDArray[np.float64] | None:
        """
        Get the points of this primitive, with its transformation applied: a
        point, or a box, curve or other primitive of no size.

        Returns
        -------
        numpy.ndarray, or None
            The points, shape (N, 3), Cartesian, in drawing units. None if
            there are none.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> csx = ContinuousStructure()
        >>> point = csx.AddProbe('probe', 0).AddPoint([1, 2, 3])
        >>> print(point.GetPoints().tolist())
        [[1.0, 2.0, 3.0]]
        """
        cdef vector[double] points
        if not self._ptr().GetPoints(points):
            return None
        return np.array(points, dtype=np.float64).reshape(-1, 3)

    def GetPrimitiveUsed(self) -> bool:
        """
        Get the used flag, which a solver sets for primitives it has found
        in its mesh.

        Returns
        -------
        bool
            The flag.
        """
        return self._ptr().GetPrimitiveUsed()

    def SetPrimitiveUsed(self, val: bool) -> None:
        """
        Set the used flag.

        Parameters
        ----------
        val : bool
            The flag.
        """
        self._ptr().SetPrimitiveUsed(val)

    def GetTransform(self) -> CSTransform:
        """
        Get the transformation of this primitive, creating an empty one if
        there is none.

        Returns
        -------
        CSTransform
            The transformation; changing it changes the primitive.
        """
        return CSTransform.fromPtr(self._ptr().GetTransform())

    def AddTransform(self, transform: str, *args: Any, **kw: Any) -> None:
        """
        Add an operation to the transformation of this primitive.

        The same as ``prim.GetTransform().AddTransform(...)``; see
        :meth:`CSXCAD.CSTransform.CSTransform.AddTransform` for the names
        and their arguments.

        Parameters
        ----------
        transform : str
            The operation: ``'Translate'``, ``'RotateAxis'``,
            ``'RotateOrigin'``, ``'Scale'`` or ``'Matrix'``.
        *args, **kw
            Its arguments.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> metal = ContinuousStructure().AddMetal('metal')
        >>> box = metal.AddBox([0, 0, 0], [1, 1, 1])
        >>> box.AddTransform('Translate', [10, 0, 0])
        >>> box.IsInside([10.5, 0.5, 0.5])
        True
        """
        tr = self.GetTransform()
        tr.AddTransform(transform, *args, **kw)

    def HasTransform(self) -> bool:
        """
        Check if this primitive has a transformation, without creating one.

        Returns
        -------
        bool
            True if it has one.
        """
        return self._ptr().HasTransform()

    def SetCoordinateSystem(self, cs_type: CoordSystemType | None) -> None:
        """
        Set the coordinate system of this primitive's coordinates.

        Parameters
        ----------
        cs_type : {0, 1}, CoordinateSystem or None
            0 for Cartesian, 1 for cylindrical coordinates, None to use
            the coordinate system of the structure.

        Raises
        ------
        ValueError
            For any other value.
        """
        if cs_type not in [CSRectGrid.CoordinateSystem.CARTESIAN, CSRectGrid.CoordinateSystem.CYLINDRICAL, None]:
            raise ValueError(f'unknown coordinate system {cs_type!r}, use 0 (Cartesian), 1 (cylindrical) or None')
        if cs_type is None:
            cs_type = CSRectGrid.CoordinateSystem.UNDEFINED_CS
        self._ptr().SetCoordinateSystem(cs_type)

    def GetCoordinateSystem(self) -> CoordinateSystem | None:
        """
        Get the coordinate system of this primitive's coordinates.

        Returns
        -------
        CoordinateSystem or None
            ``CARTESIAN`` (0) or ``CYLINDRICAL`` (1), None if it uses the
            coordinate system of the structure.
        """
        cs_type = self._ptr().GetCoordinateSystem()
        if cs_type == CSRectGrid.CoordinateSystem.UNDEFINED_CS:
            return None
        return cs_type

    def Update(self) -> tuple[bool, str]:
        """
        Evaluate the primitive's values and check them.

        Returns
        -------
        success : bool
            False if a value cannot be evaluated or is invalid.
        message : str
            What is wrong, empty on success.
        """
        cdef string s
        succ = self._ptr().Update(&s)
        return succ, s.decode('UTF-8')


###############################################################################
cdef class CSPrimPoint(CSPrimitives):
    """
    A single point.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> probe = ContinuousStructure().AddProbe('ut', p_type=0)
    >>> point = probe.AddPoint([1, 2, 3])
    >>> point.GetCoord().tolist()
    [1.0, 2.0, 3.0]
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, coord: Vec3 | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a point; ``prop.AddPoint(coord)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the point belongs to.
        coord : sequence of 3 floats, optional
            The coordinate, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimPoint, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimPoint(pset.thisptr, prop.thisptr)
        try:
            if coord is not None:
                self.SetCoord(coord)
            super(CSPrimPoint, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'coord={_fmt(self.GetCoord())}']
    def SetCoord(self, coord: Vec3) -> None:
        """
        Set the coordinate of the point.

        Parameters
        ----------
        coord : sequence of 3 floats
            The coordinate, in drawing units.
        """
        ptr = <_CSPrimPoint*>self._ptr()
        CheckVec(coord, 'coord')
        for n in range(3):
            ptr.SetCoord(n, coord[n])

    def GetCoord(self) -> npt.NDArray[np.float64]:
        """
        Get the coordinate of the point.

        Returns
        -------
        numpy.ndarray
            The coordinate, shape (3,), in drawing units.
        """
        ptr = <_CSPrimPoint*>self._ptr()
        coord = np.zeros(3)
        for n in range(3):
            coord[n] = ptr.GetCoord(n)
        return coord

###############################################################################
cdef class CSPrimBox(CSPrimitives):
    """
    A box between two corners.

    In Cartesian coordinates it is a cuboid; in cylindrical coordinates the
    corners are (r, a, z) and it is a section of a cylindrical shell. A box
    with zero size in one direction is a sheet, in two a line.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> box = metal.AddBox(start=[0, 0, 0], stop=[10, 20, 0])   # a sheet
    >>> box.GetDimension()
    2
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, start: Vec3 | None = None, stop: Vec3 | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a box; ``prop.AddBox(start, stop)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the box belongs to.
        start, stop : sequence of 3 floats, optional
            Two opposite corners, in drawing units, in any order.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimBox, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimBox(pset.thisptr, prop.thisptr)
        try:
            if start is not None:
                self.SetStart(start)
            if stop is not None:
                self.SetStop(stop)
            super(CSPrimBox, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'start={_fmt(self.GetStart())}', f'stop={_fmt(self.GetStop())}']
    def SetStart(self, coord: Vec3) -> None:
        """
        Set the first corner.

        Parameters
        ----------
        coord : sequence of 3 floats
            The corner, in drawing units.
        """
        ptr = <_CSPrimBox*>self._ptr()
        CheckVec(coord, 'start')
        for n in range(3):
            ptr.SetCoord(2*n, coord[n])

    def SetStop(self, coord: Vec3) -> None:
        """
        Set the second corner.

        Parameters
        ----------
        coord : sequence of 3 floats
            The corner, in drawing units.
        """
        ptr = <_CSPrimBox*>self._ptr()
        CheckVec(coord, 'stop')
        for n in range(3):
            ptr.SetCoord(2*n+1, coord[n])

    def GetStart(self) -> npt.NDArray[np.float64]:
        """
        Get the first corner.

        Returns
        -------
        numpy.ndarray
            The corner as given, shape (3,), in drawing units.
        """
        ptr = <_CSPrimBox*>self._ptr()
        coord = np.zeros(3)
        for n in range(3):
            coord[n] = ptr.GetCoord(2*n)
        return coord

    def GetStop(self) -> npt.NDArray[np.float64]:
        """
        Get the second corner.

        Returns
        -------
        numpy.ndarray
            The corner as given, shape (3,), in drawing units.
        """
        ptr = <_CSPrimBox*>self._ptr()
        coord = np.zeros(3)
        for n in range(3):
            coord[n] = ptr.GetCoord(2*n+1)
        return coord

###############################################################################
cdef class CSPrimCylinder(CSPrimitives):
    """
    A cylinder around the axis from `start` to `stop`, with a radius.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> cyl = metal.AddCylinder([0, 0, 0], [0, 0, 10], radius=2)
    >>> cyl.GetRadius()
    2.0
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, start: Vec3 | None = None, stop: Vec3 | None = None, radius: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a cylinder; ``prop.AddCylinder(start, stop, radius)`` does the
        same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the cylinder belongs to.
        start, stop : sequence of 3 floats, optional
            The ends of the axis, in drawing units.
        radius : float, optional
            The radius, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimCylinder, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimCylinder(pset.thisptr, prop.thisptr)
        try:
            if start is not None:
                self.SetStart(start)
            if stop is not None:
                self.SetStop(stop)
            if radius is not None:
                self.SetRadius(radius)
            super(CSPrimCylinder, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'start={_fmt(self.GetStart())}', f'stop={_fmt(self.GetStop())}', f'radius={_fmt(self.GetRadius())}']
    def SetStart(self, coord: Vec3) -> None:
        """
        Set the start of the axis.

        Parameters
        ----------
        coord : sequence of 3 floats
            The point, in drawing units.
        """
        ptr = <_CSPrimCylinder*>self._ptr()
        CheckVec(coord, 'start')
        for n in range(3):
            ptr.SetCoord(2*n, coord[n])

    def SetStop(self, coord: Vec3) -> None:
        """
        Set the end of the axis.

        Parameters
        ----------
        coord : sequence of 3 floats
            The point, in drawing units.
        """
        ptr = <_CSPrimCylinder*>self._ptr()
        CheckVec(coord, 'stop')
        for n in range(3):
            ptr.SetCoord(2*n+1, coord[n])

    def GetStart(self) -> npt.NDArray[np.float64]:
        """
        Get the start of the axis.

        Returns
        -------
        numpy.ndarray
            The point, shape (3,), in drawing units.
        """
        ptr = <_CSPrimCylinder*>self._ptr()
        coord = np.zeros(3)
        for n in range(3):
            coord[n] = ptr.GetCoord(2*n)
        return coord

    def GetStop(self) -> npt.NDArray[np.float64]:
        """
        Get the end of the axis.

        Returns
        -------
        numpy.ndarray
            The point, shape (3,), in drawing units.
        """
        ptr = <_CSPrimCylinder*>self._ptr()
        coord = np.zeros(3)
        for n in range(3):
            coord[n] = ptr.GetCoord(2*n+1)
        return coord

    def SetRadius(self, val: float) -> None:
        """
        Set the radius.

        Parameters
        ----------
        val : float
            The radius, in drawing units.
        """
        ptr = <_CSPrimCylinder*>self._ptr()
        ptr.SetRadius(val)

    def GetRadius(self) -> float:
        """
        Get the radius.

        Returns
        -------
        float
            The radius, in drawing units.
        """
        ptr = <_CSPrimCylinder*>self._ptr()
        return ptr.GetRadius()

###############################################################################
cdef class CSPrimCylindricalShell(CSPrimCylinder):
    """
    A hollow cylinder: the material lies within `shell_width`/2 of the
    radius, inside and outside.
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, start: Vec3 | None = None, stop: Vec3 | None = None, radius: float | None = None, shell_width: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a cylindrical shell; ``prop.AddCylindricalShell(start, stop,
        radius, shell_width)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the shell belongs to.
        start, stop : sequence of 3 floats, optional
            The ends of the axis, in drawing units.
        radius : float, optional
            The radius of the middle of the shell, in drawing units.
        shell_width : float, optional
            The thickness of the shell, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimCylindricalShell, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimCylindricalShell(pset.thisptr, prop.thisptr)
        try:
            if shell_width is not None:
                self.SetShellWidth(shell_width)
            super(CSPrimCylindricalShell, self).__init__(pset, prop, start=start, stop=stop, radius=radius, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return super(CSPrimCylindricalShell, self)._repr_items() + [f'shell_width={_fmt(self.GetShellWidth())}']
    def SetShellWidth(self, val: float) -> None:
        """
        Set the thickness of the shell.

        Parameters
        ----------
        val : float
            The thickness, in drawing units.
        """
        ptr = <_CSPrimCylindricalShell*>self._ptr()
        ptr.SetShellWidth(val)

    def GetShellWidth(self) -> float:
        """
        Get the thickness of the shell.

        Returns
        -------
        float
            The thickness, in drawing units.
        """
        ptr = <_CSPrimCylindricalShell*>self._ptr()
        return ptr.GetShellWidth()

###############################################################################
cdef class CSPrimSphere(CSPrimitives):
    """
    A sphere with a center and a radius.
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, center: Vec3 | None = None, radius: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a sphere; ``prop.AddSphere(center, radius)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the sphere belongs to.
        center : sequence of 3 floats, optional
            The center, in drawing units.
        radius : float, optional
            The radius, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimSphere, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimSphere(pset.thisptr, prop.thisptr)
        try:
            if center is not None:
                self.SetCenter(center)
            if radius is not None:
                self.SetRadius(radius)
            super(CSPrimSphere, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'center={_fmt(self.GetCenter())}', f'radius={_fmt(self.GetRadius())}']
    def SetCenter(self, coord: Vec3) -> None:
        """
        Set the center.

        Parameters
        ----------
        coord : sequence of 3 floats
            The center, in drawing units.
        """
        ptr = <_CSPrimSphere*>self._ptr()
        CheckVec(coord, 'center')
        ptr.SetCenter(coord[0], coord[1], coord[2])

    def GetCenter(self) -> npt.NDArray[np.float64]:
        """
        Get the center.

        Returns
        -------
        numpy.ndarray
            The center, shape (3,), in drawing units.
        """
        ptr = <_CSPrimSphere*>self._ptr()
        coord = np.zeros(3)
        for n in range(3):
            coord[n] = ptr.GetCoord(n)
        return coord

    def SetRadius(self, val: float) -> None:
        """
        Set the radius.

        Parameters
        ----------
        val : float
            The radius, in drawing units.
        """
        ptr = <_CSPrimSphere*>self._ptr()
        ptr.SetRadius(val)

    def GetRadius(self) -> float:
        """
        Get the radius.

        Returns
        -------
        float
            The radius, in drawing units.
        """
        ptr = <_CSPrimSphere*>self._ptr()
        return ptr.GetRadius()

###############################################################################
cdef class CSPrimSphericalShell(CSPrimSphere):
    """
    A hollow sphere: the material lies within `shell_width`/2 of the
    radius, inside and outside.
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, center: Vec3 | None = None, radius: float | None = None, shell_width: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a spherical shell; ``prop.AddSphericalShell(center, radius,
        shell_width)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the shell belongs to.
        center : sequence of 3 floats, optional
            The center, in drawing units.
        radius : float, optional
            The radius of the middle of the shell, in drawing units.
        shell_width : float, optional
            The thickness of the shell, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimSphericalShell, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimSphericalShell(pset.thisptr, prop.thisptr)
        try:
            if shell_width is not None:
                self.SetShellWidth(shell_width)
            super(CSPrimSphericalShell, self).__init__(pset, prop, center=center, radius=radius, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return super(CSPrimSphericalShell, self)._repr_items() + [f'shell_width={_fmt(self.GetShellWidth())}']
    def SetShellWidth(self, val: float) -> None:
        """
        Set the thickness of the shell.

        Parameters
        ----------
        val : float
            The thickness, in drawing units.
        """
        ptr = <_CSPrimSphericalShell*>self._ptr()
        ptr.SetShellWidth(val)

    def GetShellWidth(self) -> float:
        """
        Get the thickness of the shell.

        Returns
        -------
        float
            The thickness, in drawing units.
        """
        ptr = <_CSPrimSphericalShell*>self._ptr()
        return ptr.GetShellWidth()

###############################################################################
cdef class CSPrimPolygon(CSPrimitives):
    """
    A flat polygon in a plane normal to x, y or z.

    The points are pairs of the two coordinates in the plane, in cyclic
    order after the normal direction: (y, z) for a normal x, (z, x) for y,
    (x, y) for z. `elevation` is the position of the plane along the normal.

    Examples
    --------
    A half circle in the plane z = 1:

    >>> import numpy as np
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> ang = np.linspace(0, np.pi, 21)
    >>> poly = metal.AddPolygon([5*np.cos(ang), 5*np.sin(ang)], norm_dir='z', elevation=1)
    >>> poly.GetQtyCoords()
    21
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, points: Points2 | None = None, norm_dir: Direction | None = None, elevation: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a polygon; ``prop.AddPolygon(points, norm_dir, elevation)``
        does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the polygon belongs to.
        points : array_like, shape (2, N), optional
            The corners as two sequences, shape (2, N), see the class.
        norm_dir : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}, optional
            The normal of the plane.
        elevation : float, optional
            Position of the plane along the normal, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.

        Raises
        ------
        ValueError
            If `points` is not two sequences of the same length.
        """
        if no_init:
            super(CSPrimPolygon, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimPolygon(pset.thisptr, prop.thisptr)
        try:
            if points is not None:
                if len(points)!=2:
                    raise ValueError(f'points must be two sequences (shape (2, N)), got {len(points)}')
                self.SetCoords(points[0], points[1])
            if norm_dir is not None:
                self.SetNormDir(norm_dir)
            if elevation is not None:
                self.SetElevation(elevation)
            super(CSPrimPolygon, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'points=<2x{self.GetQtyCoords()}>', f'norm_dir={_dir_name(self.GetNormDir())}', f'elevation={_fmt(self.GetElevation())}']
    def SetCoords(self, x0: Lines, x1: Lines) -> None:
        """
        Set the corners, replacing the existing ones.

        Parameters
        ----------
        x0, x1 : sequence of floats
            The two coordinates of the corners in the plane, see the class,
            in drawing units.

        Raises
        ------
        ValueError
            If they are empty or of different lengths.
        """
        if len(x0)!=len(x1):
            raise ValueError(f'SetCoords: x0 and x1 must have the same length, got {len(x0)} and {len(x1)}')
        if len(x0)==0:
            raise ValueError('SetCoords: no coordinates given')

        ptr = <_CSPrimPolygon*>self._ptr()
        ptr.ClearCoords()
        for n in range(len(x0)):
            ptr.AddCoord(x0[n])
            ptr.AddCoord(x1[n])

    def GetCoords(self) -> tuple[npt.NDArray[np.float64], npt.NDArray[np.float64]]:
        """
        Get the corners.

        Returns
        -------
        x0, x1 : numpy.ndarray
            The two coordinates of the corners in the plane, in drawing
            units.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        N = ptr.GetQtyCoords()
        x0 = np.zeros(N)
        x1 = np.zeros(N)
        for n in range(N):
            x0[n] = ptr.GetCoord(2*n)
            x1[n] = ptr.GetCoord(2*n+1)
        return x0, x1

    def GetQtyCoords(self) -> int:
        """
        Get the number of corners.

        Returns
        -------
        int
            The number of corners.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        return ptr.GetQtyCoords()

    def ClearCoords(self) -> None:
        """
        Remove all corners.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        ptr.ClearCoords()

    def SetNormDir(self, ny: Direction) -> None:
        """
        Set the normal of the plane.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The normal direction.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        ptr.SetNormDir(CheckNyDir(ny))

    def GetNormDir(self) -> int:
        """
        Get the normal of the plane.

        Returns
        -------
        int
            0, 1 or 2 for x, y or z.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        return ptr.GetNormDir()

    def SetElevation(self, val: float) -> None:
        """
        Set the position of the plane along the normal.

        Parameters
        ----------
        val : float
            The position, in drawing units.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        ptr.SetElevation(val)

    def GetElevation(self) -> float:
        """
        Get the position of the plane along the normal.

        Returns
        -------
        float
            The position, in drawing units.
        """
        ptr = <_CSPrimPolygon*>self._ptr()
        return ptr.GetElevation()

###############################################################################
cdef class CSPrimLinPoly(CSPrimPolygon):
    """
    A polygon extruded along its normal, from `elevation` to `elevation` +
    `length`.

    Examples
    --------
    A half disc, 1 thick, from z = 0.5 to 1.5:

    >>> import numpy as np
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> ang = np.linspace(0, np.pi, 21)
    >>> lp = metal.AddLinPoly([5*np.cos(ang), 5*np.sin(ang)], 'z', 0.5, length=1)
    >>> lp.GetLength()
    1.0
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, points: Points2 | None = None, norm_dir: Direction | None = None, elevation: float | None = None, length: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create an extruded polygon; ``prop.AddLinPoly(points, norm_dir,
        elevation, length)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the polygon belongs to.
        points : array_like, shape (2, N), optional
            The corners as two sequences, shape (2, N), see
            :class:`CSPrimPolygon`.
        norm_dir : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}, optional
            The normal of the plane, the direction of the extrusion.
        elevation : float, optional
            Position of the base along the normal, in drawing units.
        length : float, optional
            Length of the extrusion, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimLinPoly, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimLinPoly(pset.thisptr, prop.thisptr)
        try:
            if length is not None:
                self.SetLength(length)
            super(CSPrimLinPoly, self).__init__(pset, prop, points=points, norm_dir=norm_dir, elevation=elevation, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return super(CSPrimLinPoly, self)._repr_items() + [f'length={_fmt(self.GetLength())}']
    def SetLength(self, val: float) -> None:
        """
        Set the length of the extrusion.

        Parameters
        ----------
        val : float
            The length, in drawing units.
        """
        ptr = <_CSPrimLinPoly*>self._ptr()
        ptr.SetLength(val)

    def GetLength(self) -> float:
        """
        Get the length of the extrusion.

        Returns
        -------
        float
            The length, in drawing units.
        """
        ptr = <_CSPrimLinPoly*>self._ptr()
        return ptr.GetLength()

###############################################################################
cdef class CSPrimRotPoly(CSPrimPolygon):
    """
    A polygon rotated around an axis in its plane, through the origin.

    The rotation runs from the start to the stop angle, in radians, a full
    turn (0, 2 pi) unless set.

    Examples
    --------
    A half disc in the plane z = 0, rotated around the x-axis to a sphere:

    >>> import numpy as np
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> ang = np.linspace(0, np.pi, 21)
    >>> rp = metal.AddRotPoly([5*np.cos(ang), 5*np.sin(ang)], 'z', 0, rot_axis='x', angle=[0, 2*np.pi])
    >>> rp.GetRotAxisDir()
    0
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, points: Points2 | None = None, norm_dir: Direction | None = None, elevation: float | None = None, rot_axis: Direction | None = None, angle: Sequence[float] | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a rotated polygon; ``prop.AddRotPoly(points, norm_dir,
        elevation, rot_axis, angle)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the polygon belongs to.
        points : array_like, shape (2, N), optional
            The corners as two sequences, shape (2, N), see
            :class:`CSPrimPolygon`.
        norm_dir : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}, optional
            The normal of the plane of the polygon.
        elevation : float, optional
            Position of the plane along the normal, in drawing units.
        rot_axis : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}, optional
            The rotation axis, in the plane of the polygon.
        angle : sequence of 2 floats, optional
            Start and stop angle of the rotation, in radians.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.

        Raises
        ------
        ValueError
            If `angle` is not two values.
        """
        if no_init:
            super(CSPrimRotPoly, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimRotPoly(pset.thisptr, prop.thisptr)
        try:
            if rot_axis is not None:
                self.SetRotAxisDir(rot_axis)
            if angle is not None:
                CheckVec(angle, 'angle', 2)
                self.SetAngle(angle[0], angle[1])
            super(CSPrimRotPoly, self).__init__(pset, prop, points=points, norm_dir=norm_dir, elevation=elevation, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return super(CSPrimRotPoly, self)._repr_items() + [f'rot_axis={_dir_name(self.GetRotAxisDir())}', f'angle={_fmt(self.GetAngle())}']
    def SetRotAxisDir(self, ny: Direction) -> None:
        """
        Set the rotation axis.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The axis, in the plane of the polygon.
        """
        ptr = <_CSPrimRotPoly*>self._ptr()
        ptr.SetRotAxisDir(CheckNyDir(ny))

    def GetRotAxisDir(self) -> int:
        """
        Get the rotation axis.

        Returns
        -------
        int
            0, 1 or 2 for x, y or z.
        """
        ptr = <_CSPrimRotPoly*>self._ptr()
        return ptr.GetRotAxisDir()

    def SetAngle(self, a0: float, a1: float) -> None:
        """
        Set the start and stop angle of the rotation.

        Parameters
        ----------
        a0, a1 : float
            Start and stop angle, in radians; (0, 2 pi) is a full turn.
        """
        ptr = <_CSPrimRotPoly*>self._ptr()
        ptr.SetAngle(0, a0)
        ptr.SetAngle(1, a1)

    def GetAngle(self) -> tuple[float, float]:
        """
        Get the start and stop angle of the rotation.

        Returns
        -------
        a0, a1 : float
            Start and stop angle, in radians.
        """
        ptr = <_CSPrimRotPoly*>self._ptr()
        return ptr.GetAngle(0), ptr.GetAngle(1)

###############################################################################
cdef class CSPrimCurve(CSPrimitives):
    """
    A polyline through 3D points, a line without thickness (see
    :class:`CSPrimWire` for one with a radius).

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> curve = metal.AddCurve([[0, 0, 1], [0, 1, 1], [0, 1, 3]])   # x, y, z
    >>> curve.AddPoint([2, 0, 5])
    >>> curve.GetNumberOfPoints()
    4
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, points: Points3 | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a curve; ``prop.AddCurve(points)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the curve belongs to.
        points : array_like, shape (3, N), optional
            The points as three sequences x, y, z, shape (3, N), in drawing
            units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.

        Raises
        ------
        ValueError
            If `points` is not three sequences.
        """
        if no_init:
            super(CSPrimCurve, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimCurve(pset.thisptr, prop.thisptr)
        try:
            if points is not None:
                if len(points)!=3:
                    raise ValueError(f'points must be three sequences x, y, z (shape (3, N)), got {len(points)}')
                self.SetPoints(points[0], points[1], points[2])
            super(CSPrimCurve, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'points=<3x{self.GetNumberOfPoints()}>']
    def AddPoint(self, point: Vec3) -> None:
        """
        Append a point.

        Parameters
        ----------
        point : sequence of 3 floats
            The point, in drawing units.
        """
        CheckVec(point, 'point')
        ptr = <_CSPrimCurve*>self._ptr()
        cdef double dp[3]
        for n in range(3):
            dp[n] = point[n]
        ptr.AddPoint(dp)

    def SetPoints(self, x: Lines, y: Lines, z: Lines) -> None:
        """
        Set the points, replacing the existing ones.

        Parameters
        ----------
        x, y, z : sequence of floats
            The coordinates of the points, in drawing units.

        Raises
        ------
        ValueError
            If they are empty or of different lengths.
        """
        if not len(x)==len(y)==len(z):
            raise ValueError(f'SetPoints: x, y and z must have the same length, got {len(x)}, {len(y)} and {len(z)}')
        if len(x)==0:
            raise ValueError('SetPoints: no points given')
        ptr = <_CSPrimCurve*>self._ptr()
        ptr.ClearPoints()
        cdef double dp[3]
        for n in range(len(x)):
            dp[0] = x[n]
            dp[1] = y[n]
            dp[2] = z[n]
            ptr.AddPoint(dp)

    def GetPoint(self, idx: int) -> npt.NDArray[np.float64]:
        """
        Get one point.

        Parameters
        ----------
        idx : int
            Index of the point.

        Returns
        -------
        numpy.ndarray
            The point, shape (3,), in drawing units.

        Raises
        ------
        IndexError
            If `idx` is out of range.
        """
        ptr = <_CSPrimCurve*>self._ptr()
        cdef double dp[3]
        if not ptr.GetPoint(idx, dp):
            raise IndexError(f'GetPoint: point index {idx} out of range for {ptr.GetNumberOfPoints()} points')
        point = np.zeros(3)
        for n in range(3):
            point[n] = dp[n]
        return point

    def ClearPoints(self) -> None:
        """
        Remove all points.
        """
        ptr = <_CSPrimCurve*>self._ptr()
        ptr.ClearPoints()

    def GetNumberOfPoints(self) -> int:
        """
        Get the number of points.

        Returns
        -------
        int
            The number of points.
        """
        ptr = <_CSPrimCurve*>self._ptr()
        return ptr.GetNumberOfPoints()


###############################################################################
cdef class CSPrimWire(CSPrimCurve):
    """
    A wire: a polyline through 3D points, with a radius.
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, points: Points3 | None = None, radius: float | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a wire; ``prop.AddWire(points, radius)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the wire belongs to.
        points : array_like, shape (3, N), optional
            The points as three sequences x, y, z, shape (3, N), in drawing
            units.
        radius : float, optional
            The radius, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimWire, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimWire(pset.thisptr, prop.thisptr)
        try:
            if radius is not None:
                self.SetWireRadius(radius)
            super(CSPrimWire, self).__init__(pset, prop, points=points, priority=priority)
        except BaseException:
            _discard(self)
            raise


    def _repr_items(self):
        return super(CSPrimWire, self)._repr_items() + [f'radius={_fmt(self.GetWireRadius())}']
    def SetWireRadius(self, val: float) -> None:
        """
        Set the radius.

        Parameters
        ----------
        val : float
            The radius, in drawing units.
        """
        ptr = <_CSPrimWire*>self._ptr()
        ptr.SetWireRadius(val)

    def GetWireRadius(self) -> float:
        """
        Get the radius.

        Returns
        -------
        float
            The radius, in drawing units.
        """
        ptr = <_CSPrimWire*>self._ptr()
        return ptr.GetWireRadius()

###############################################################################
cdef class CSPrimPolyhedron(CSPrimitives):
    """
    A solid bounded by flat faces, given as vertices and faces that list
    vertex indices.

    Examples
    --------
    A tetrahedron:

    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> ph = metal.AddPolyhedron()
    >>> for v in ([0, 0, 0], [1, 0, 0], [0, 1, 0], [0, 0, 1]):
    ...     ph.AddVertex(*v)
    >>> for f in ([0, 2, 1], [0, 1, 3], [0, 3, 2], [1, 2, 3]):
    ...     ph.AddFace(f)
    >>> ph.GetNumFaces()
    4
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, priority: int = 0, no_init: bool = False):
        """
        Create an empty polyhedron; ``prop.AddPolyhedron()`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the polyhedron belongs to.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimPolyhedron, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimPolyhedron(pset.thisptr, prop.thisptr)
        try:
            super(CSPrimPolyhedron, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'vertices={self.GetNumVertices()}', f'faces={self.GetNumFaces()}']
    def Reset(self) -> None:
        """
        Remove all vertices and faces.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        ptr.Reset()

    def AddVertex(self, x: float, y: float, z: float) -> None:
        """
        Append a vertex; the first one has index 0.

        Parameters
        ----------
        x, y, z : float
            The vertex, in drawing units.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        ptr.AddVertex(x, y, z)

    def GetVertex(self, idx: int) -> npt.NDArray[np.float64]:
        """
        Get one vertex.

        Parameters
        ----------
        idx : int
            Index of the vertex.

        Returns
        -------
        numpy.ndarray
            The vertex, shape (3,), in drawing units.

        Raises
        ------
        IndexError
            If `idx` is out of range.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        if idx<0 or idx>=ptr.GetNumVertices():
            raise IndexError(f'GetVertex: vertex index {idx} out of range for {ptr.GetNumVertices()} vertices')
        cdef double* p
        p = ptr.GetVertex(idx)
        if p==NULL:
            raise RuntimeError(f'GetVertex: no data for vertex {idx}')
        pyp = np.zeros(3)
        for n in range(3):
            pyp[n] = p[n]
        return pyp

    def GetNumVertices(self) -> int:
        """
        Get the number of vertices.

        Returns
        -------
        int
            The number of vertices.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        return ptr.GetNumVertices()

    def GetFaceValid(self, idx: int) -> bool:
        """
        Check that a face is valid.

        Parameters
        ----------
        idx : int
            Index of the face.

        Returns
        -------
        bool
            True if valid.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        return ptr.GetFaceValid(idx)

    def AddFace(self, verts: Sequence[int]) -> None:
        """
        Append a face.

        Parameters
        ----------
        verts : sequence of int
            Indices of its corners, of vertices added before; three or more,
            in order around the face.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        ptr.AddFace(verts)

    def GetFace(self, idx: int) -> npt.NDArray[np.int32]:
        """
        Get the vertex indices of one face.

        Parameters
        ----------
        idx : int
            Index of the face.

        Returns
        -------
        numpy.ndarray
            The vertex indices, in order around the face.

        Raises
        ------
        IndexError
            If `idx` is out of range.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        if idx<0 or idx>=ptr.GetNumFaces():
            raise IndexError(f'GetFace: face index {idx} out of range for {ptr.GetNumFaces()} faces')
        cdef int *i_v
        cdef unsigned int numVert=0
        i_v = ptr.GetFace(idx, numVert)
        if i_v==NULL:
            raise RuntimeError(f'GetFace: no data for face {idx}')
        face = np.zeros(numVert, np.int32)
        for n in range(numVert):
            face[n] = i_v[n]
        return face

    def GetNumFaces(self) -> int:
        """
        Get the number of faces.

        Returns
        -------
        int
            The number of faces.
        """
        ptr = <_CSPrimPolyhedron*>self._ptr()
        return ptr.GetNumFaces()

###############################################################################
cdef class CSPrimPolyhedronReader(CSPrimPolyhedron):
    """
    A polyhedron read from an STL or PLY file.

    The file is read when the structure is used, e.g. by a solver, or by
    `ReadFile`. Its coordinates are taken as drawing units.
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, filename: str | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a polyhedron from a file; ``prop.AddPolyhedronReader(filename)``
        does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the polyhedron belongs to.
        filename : str, optional
            The file, ``.stl`` or ``.ply``.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimPolyhedronReader, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimPolyhedronReader(pset.thisptr, prop.thisptr)
        try:
            if filename is not None:
                self.SetFilename(filename)
            super(CSPrimPolyhedronReader, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'filename={self.GetFilename()!r}']
    def SetFilename(self, fn: str) -> None:
        """
        Set the file to read, and the file type from its extension.

        Parameters
        ----------
        fn : str
            The file; ``.stl`` sets type 1, ``.ply`` type 2 (in any case),
            anything else 0 (unknown, see `SetFileType`).
        """
        ptr = <_CSPrimPolyhedronReader*>self._ptr()
        if fn.lower().endswith('.stl'):
            self.SetFileType(1)
        elif fn.lower().endswith('.ply'):
            self.SetFileType(2)
        else:
            self.SetFileType(0)
        ptr.SetFilename(fn.encode('UTF-8'))

    def GetFilename(self) -> str:
        """
        Get the file to read.

        Returns
        -------
        str
            The file name.
        """
        ptr = <_CSPrimPolyhedronReader*>self._ptr()
        return ptr.GetFilename().decode('UTF-8')

    def SetFileType(self, t: int) -> None:
        """
        Set the file type.

        Parameters
        ----------
        t : {0, 1, 2}
            1 for STL, 2 for PLY, 0 for unknown, which cannot be read.
        """
        ptr = <_CSPrimPolyhedronReader*>self._ptr()
        ptr.SetFileType(t)

    def GetFileType(self) -> int:
        """
        Get the file type.

        Returns
        -------
        int
            1 for STL, 2 for PLY, 0 for unknown.
        """
        ptr = <_CSPrimPolyhedronReader*>self._ptr()
        return ptr.GetFileType()

    def ReadFile(self) -> bool:
        """
        Read the file now.

        Returns
        -------
        bool
            True.

        Raises
        ------
        RuntimeError
            If the file cannot be read; the reason is printed.
        """
        ptr = <_CSPrimPolyhedronReader*>self._ptr()
        success = ptr.ReadFile()
        if success != True:
            raise RuntimeError('Cannot read file {}. Check file name, file location, or its content.'.format(self.GetFilename()))
        return success

###############################################################################
cdef class CSPrimMultiBox(CSPrimitives):
    """
    A set of boxes, as one primitive; e.g. for a voxelised object.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> metal = ContinuousStructure().AddMetal('metal')
    >>> mb = metal.AddMultiBox([([0, 0, 0], [1, 1, 1]), ([2, 0, 0], [3, 1, 1])])
    >>> mb.GetQtyBoxes()
    2
    """
    def __init__(self, ParameterSet pset, CSProperties prop, *, boxes: Sequence[tuple[Vec3, Vec3]] | None = None, priority: int = 0, no_init: bool = False):
        """
        Create a multi-box; ``prop.AddMultiBox(boxes)`` does the same.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        prop : CSProperties
            The property the boxes belong to.
        boxes : sequence of (start, stop), optional
            The boxes, each as two opposite corners, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPrimMultiBox, self).__init__(pset, prop, no_init=True)
            return
        if not self.thisptr:
            _check_parents(pset, prop)
            self.thisptr = new _CSPrimMultiBox(pset.thisptr, prop.thisptr)
        try:
            if boxes is not None:
                for start, stop in boxes:
                    self.AddBox(start, stop)
            super(CSPrimMultiBox, self).__init__(pset, prop, priority=priority)
        except BaseException:
            _discard(self)
            raise

    def _repr_items(self):
        return [f'boxes={self.GetQtyBoxes()}']
    def AddBox(self, start: Vec3, stop: Vec3) -> CSPrimMultiBox:
        """
        Add a box.

        Parameters
        ----------
        start, stop : sequence of 3 floats
            Two opposite corners, in drawing units.

        Returns
        -------
        CSPrimMultiBox
            This multi-box, for chaining.
        """
        CheckVec(start, 'start')
        CheckVec(stop, 'stop')
        cdef _CSPrimMultiBox *ptr = <_CSPrimMultiBox*>self._ptr()
        cdef int idx = ptr.GetQtyBoxes()
        ptr.AddBox(-1)
        for n in range(3):
            ptr.SetCoord(idx * 6 + 2 * n,     start[n])
            ptr.SetCoord(idx * 6 + 2 * n + 1, stop[n])
        return self

    def GetBox(self, idx: int) -> tuple[npt.NDArray[np.float64], npt.NDArray[np.float64]]:
        """
        Get one box.

        Parameters
        ----------
        idx : int
            Index of the box, from 0.

        Returns
        -------
        start, stop : numpy.ndarray
            Its corners, shape (3,) each, in drawing units.

        Raises
        ------
        IndexError
            If `idx` is out of range.
        """
        cdef _CSPrimMultiBox *ptr = <_CSPrimMultiBox*>self._ptr()
        if idx<0 or idx>=ptr.GetQtyBoxes():
            raise IndexError(f'GetBox: box index {idx} out of range for {ptr.GetQtyBoxes()} boxes')
        start = np.zeros(3)
        stop  = np.zeros(3)
        for n in range(3):
            start[n] = ptr.GetCoord(idx * 6 + 2 * n)
            stop[n]  = ptr.GetCoord(idx * 6 + 2 * n + 1)
        return start, stop

    def GetQtyBoxes(self) -> int:
        """
        Get the number of boxes.

        Returns
        -------
        int
            The number of boxes.
        """
        return (<_CSPrimMultiBox*>self._ptr()).GetQtyBoxes()

    def DeleteBox(self, idx: int) -> None:
        """
        Remove one box.

        Parameters
        ----------
        idx : int
            Index of the box, from 0.
        """
        (<_CSPrimMultiBox*>self._ptr()).DeleteBox(idx)

    def ClearOverlap(self) -> None:
        """
        Drop coordinates left over after the last complete box.
        """
        (<_CSPrimMultiBox*>self._ptr()).ClearOverlap()

RegisterWrapperFactory(PRIMITIVE, CSPrimitives._from_address)
