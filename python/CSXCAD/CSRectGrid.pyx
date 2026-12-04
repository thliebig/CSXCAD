# -*- coding: utf-8 -*-
# cython: language_level=3, embedsignature=True, embedsignature.format=python, annotation_typing=False
#
# Copyright (C) 2015,2016 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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
The rectilinear mesh of a ContinuousStructure (``csx.GetGrid()``).
"""

import numpy as np
cimport CSXCAD.CSRectGrid
from CSXCAD.Utilities import CheckNyDir, _fmt
from CSXCAD.SmoothMeshLines import SmoothMeshLines
from libc.stdint cimport uintptr_t
import weakref
from CSXCAD.CSObject cimport CSDestructionCallback, wrapper_destroyed
from CSXCAD.CSObject cimport resolve_owner, GRID
from CSXCAD.Utilities import RegisterWrapperFactory
from operator import index

CoordinateSystem.__doc__ = """
Coordinate system of a mesh, a structure or a primitive.

* ``CARTESIAN`` (0): x, y, z.
* ``CYLINDRICAL`` (1): r, a, z; the angle a in radians.
* ``UNDEFINED_CS`` (2): not set; a primitive then uses the one of the
  structure.
"""


cdef class CSRectGrid:
    """
    A rectilinear mesh: lines in each of the three directions, x/y/z in
    Cartesian, r/a/z in cylindrical coordinates.

    The lines are in drawing units; `SetDeltaUnit` gives a drawing unit in
    metres. In each direction the lines are kept sorted and unique. Get the
    mesh of a structure with ``csx.GetGrid()``, or set it in one go with
    ``csx.DefineGrid(...)``.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> grid = ContinuousStructure().GetGrid()
    >>> grid.SetDeltaUnit(1e-3)            # drawing unit: mm
    >>> grid.SetLines('x', [0, 10, 5])
    >>> grid.AddLine('x', 2.5)
    >>> grid.GetLines('x').tolist()
    [0.0, 2.5, 5.0, 10.0]
    """
    _instances = weakref.WeakValueDictionary()
    """ Wrapper per live C++ instance, so that looking the same object up twice
    gives the same wrapper. Weak on purpose: a wrapper nobody holds any more must
    be collectable, otherwise it would keep its owner alive forever. """

    @staticmethod
    cdef fromPtr(_CSRectGrid  *ptr):
        if ptr == NULL:
            return None
        cdef CSRectGrid cls
        cls = CSRectGrid._instances.get(<uintptr_t>ptr, None)
        # an entry whose C++ object is already gone must not be handed out: the
        # weak reference only drops it once the wrapper itself dies
        if cls is not None and cls.thisptr != NULL:
            return cls
        cls = CSRectGrid(no_init=True)
        cls._SetPtr(ptr)
        return cls

    def __cinit__(self, *, CoordSystem=None, cs_type=None, no_init=False):
        self.no_init = no_init
        if no_init==False:
            self._SetPtr(new _CSRectGrid())
            if CoordSystem is not None:
                self.SetMeshType(CoordSystem)
            elif cs_type is not None:
                self.SetMeshType(cs_type)
        else:
            self.thisptr = NULL

    def __init__(self, *, CoordSystem: CoordSystemType | None = None, cs_type: CoordSystemType | None = None, no_init: bool = False):
        """
        Create an empty mesh of its own; a structure has one already
        (``csx.GetGrid()``).

        Parameters
        ----------
        CoordSystem : {0, 1} or CoordinateSystem, optional
            0 for Cartesian (the default), 1 for cylindrical coordinates.
        cs_type : {0, 1} or CoordinateSystem, optional
            The same as `CoordSystem`, an older name.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """

    @staticmethod
    def _from_address(addr):
        """ Wrapper for the C++ instance at `addr`, \sa CSXCAD.Utilities """
        return CSRectGrid.fromPtr(<_CSRectGrid*><uintptr_t>addr)

    cdef _SetPtr(self, _CSRectGrid *ptr):
        if self.thisptr != NULL and self.thisptr != ptr:
            raise RuntimeError('Different C++ class pointer already assigned to python wrapper class!')
        self.thisptr = ptr
        CSRectGrid._instances[<uintptr_t>self.thisptr] = self
        self._owner = resolve_owner(self.thisptr)
        self.thisptr.SetDestructionCallback(<CSDestructionCallback>wrapper_destroyed,
                                           <void*>&self.thisptr)

    def __dealloc__(self):
        # drop the hook first: for an owned grid we delete the C++ object right
        # below, for a borrowed one it may already have been invalidated
        if self.thisptr != NULL:
            self.thisptr.SetDestructionCallback(NULL, NULL)
            if not self.no_init:
                del self.thisptr

    cdef _CSRectGrid* _ptr(self) except NULL:
        """ Access the C++ instance, raising if it has already been destroyed.

        The C++ instance is owned by the ContinuousStructure and can be destroyed while this
        wrapper is still referenced from python. \sa wrapper_destroyed
        """
        if self.thisptr == NULL:
            raise RuntimeError('wrapped C++ object of type {} has been deleted'.format(type(self).__name__))
        return self.thisptr

    def __repr__(self):
        if self.thisptr == NULL:
            return '<CSRectGrid, deleted>'
        cylindrical = self.GetMeshType() == CYLINDRICAL
        names = 'raz' if cylindrical else 'xyz'
        items = []
        for n in range(3):
            N = self.GetQtyLines(n)
            if N == 0:
                items.append(f'{names[n]}=0 lines')
            elif N == 1:
                items.append(f'{names[n]}=1 line [{_fmt(self.GetLine(n, 0))}]')
            else:
                items.append(f'{names[n]}={N} lines [{_fmt(self.GetLine(n, 0))} .. {_fmt(self.GetLine(n, -1))}]')
        items.append(f'unit={_fmt(self.GetDeltaUnit())}')
        if cylindrical:
            items.append('CoordSystem=1')
        return f'CSRectGrid({", ".join(items)})'

    def SetMeshType(self, cs_type: CoordSystemType) -> None:
        """
        Set the coordinate system of the mesh.

        Parameters
        ----------
        cs_type : {0, 1} or CoordinateSystem
            0 for Cartesian, 1 for cylindrical coordinates.

        Raises
        ------
        ValueError
            For any other value.
        """
        if cs_type not in [CARTESIAN, CYLINDRICAL]:
            raise ValueError(f'unknown coordinate system {cs_type!r}, use 0 (Cartesian) or 1 (cylindrical)')
        self._ptr().SetMeshType(cs_type)

    def GetMeshType(self) -> CoordinateSystem:
        """
        Get the coordinate system of the mesh.

        Returns
        -------
        CoordinateSystem
            ``CARTESIAN`` (0) or ``CYLINDRICAL`` (1).
        """
        return self._ptr().GetMeshType()

    def SetLines(self, ny: Direction, lines: Lines) -> None:
        """
        Set the lines in one direction, replacing those there.

        .. versionchanged:: 0.7.0
            The lines are sorted and duplicates are dropped, `lines` does not
            have to be given in increasing order any more.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        lines : sequence of floats
            The lines, in drawing units, in any order.

        Raises
        ------
        ValueError
            If `lines` is empty.
        """
        ny = CheckNyDir(ny)

        if len(lines)==0:
            raise ValueError('SetLines: lines must not be empty')
        self._ptr().ClearLines(ny)
        for n in range(len(lines)):
            self._ptr().AddDiscLine(ny, lines[n])

    def AddLine(self, ny: Direction, line: float | Lines) -> None:
        """
        Add one or more lines in one direction, keeping those there.

        .. versionchanged:: 0.7.0
            The lines are sorted into the existing lines, a line that is already
            present is dropped.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        line : float or sequence of floats
            A line, or several, in drawing units.

        Raises
        ------
        ValueError
            If `line` is an empty list.
        """
        ny = CheckNyDir(ny)
        if np.isscalar(line):
            self._ptr().AddDiscLine(ny, line)
            return
        if len(line)==0:
            raise ValueError('AddLine: line must be a number or a non-empty list of numbers')
        for n in range(len(line)):
            self._ptr().AddDiscLine(ny, line[n])

    def GetQtyLines(self, ny: Direction) -> int:
        """
        Get the number of lines in one direction.

        .. versionchanged:: 0.7.0
            Duplicate lines are dropped and are not counted any more.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.

        Returns
        -------
        int
            The number of lines.
        """
        ny = CheckNyDir(ny)
        return self._ptr().GetQtyLines(ny)

    def GetLine(self, ny: Direction, idx: int) -> float:
        """
        Get one line in one direction.

        The lines are always sorted and unique, index 0 is the smallest line.

        .. versionchanged:: 0.7.0
            An out of range index raises an :class:`IndexError` instead of
            returning 0, and a negative index counts from the end.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        idx : int
            Index of the line; a negative one counts from the end.

        Returns
        -------
        float
            The line, in drawing units.

        Raises
        ------
        IndexError
            If `idx` is out of range.
        """
        ny = CheckNyDir(ny)
        cdef size_t N = self._ptr().GetQtyLines(ny)
        # bounds check as Python ints, idx may be out of the size_t range
        n_lines = int(N)
        idx = index(idx)
        pos = idx + n_lines if idx<0 else idx
        if pos<0 or pos>=n_lines:
            raise IndexError('GetLine: line index {} out of range for {} lines'.format(idx, n_lines))
        idx = pos
        return self._ptr().GetLine(ny, idx)

    def GetLines(self, ny: Direction, do_sort: bool = True) -> npt.NDArray[np.float64]:
        """
        Get all lines in one direction, sorted and unique.

        .. deprecated:: 0.7.0
            The `do_sort` argument is ignored, the lines are always sorted and
            unique.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        do_sort : bool
            Ignored.

        Returns
        -------
        numpy.ndarray
            The lines, in drawing units.
        """
        ny = CheckNyDir(ny)
        cdef size_t N = self._ptr().GetQtyLines(ny)
        lines = np.zeros(N)
        for n in range(N):
            lines[n] = self._ptr().GetLine(ny, n)
        return lines

    def ClearLines(self, ny: Direction) -> None:
        """
        Remove all lines in one direction.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        """
        ny = CheckNyDir(ny)
        self._ptr().ClearLines(ny)

    def SmoothMeshLines(self, ny: Direction | Literal['all'], max_res: float, ratio: float = 1.5, check_symmetry: bool = True) -> None:
        """
        Fill in lines so that no cell is larger than `max_res` and
        neighbouring cells grow by at most `ratio`.

        The existing lines stay; see
        :func:`CSXCAD.SmoothMeshLines.SmoothMeshLines` for the algorithm.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a', 'all'}
            The direction, or ``'all'`` for each of the three.
        max_res : float
            The largest cell, in drawing units.
        ratio : float
            The largest size ratio of neighbouring cells.
        check_symmetry : bool
            Detect a symmetric set of lines and smooth one half, mirrored,
            so the result stays symmetric. False smooths the full set as is.
        """
        if ny=='all':
            for n in range(3):
                self.SmoothMeshLines(n, max_res, ratio, check_symmetry)
        else:
            lines = self.GetLines(ny)
            lines = SmoothMeshLines(lines, max_res, ratio, check_symmetry=check_symmetry)
            self.SetLines(ny, lines)

    def Clear(self) -> None:
        """
        Remove all lines and reset the drawing unit.
        """
        self._ptr().clear()

    def SetDeltaUnit(self, unit: float) -> None:
        """
        Set the drawing unit, the length of one unit of the coordinates in
        metres. It applies to the lines and to all primitives.

        Parameters
        ----------
        unit : float
            The drawing unit in m, e.g. 1e-3 for mm; the default is 1.
        """
        self._ptr().SetDeltaUnit(unit)

    def GetDeltaUnit(self) -> float:
        """
        Get the drawing unit.

        Returns
        -------
        float
            The length of one drawing unit, in m.
        """
        return self._ptr().GetDeltaUnit()

    def Sort(self, ny: Direction | Literal['all'] = 'all') -> None:
        """
        Sort the lines in one or all directions.

        .. deprecated:: 0.7.0
            The mesh lines are always sorted and unique, this method has no
            effect.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a', 'all'}
            The direction, or ``'all'``.
        """
        if ny=='all':
            for n in range(3):
                self._ptr().Sort(n)
        else:
            ny = CheckNyDir(ny)
            self._ptr().Sort(ny)

    def Snap2LineNumber(self, ny: Direction, value: float) -> tuple[int, bool]:
        """
        Find the line closest to a coordinate.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        value : float
            The coordinate, in drawing units.

        Returns
        -------
        index : int
            Index of the closest line; the first or last line for a value
            outside the mesh.
        inside : bool
            Whether `value` lies within the first and last line.
        """
        ny = CheckNyDir(ny)
        cdef bool inside=False
        pos = self._ptr().Snap2LineNumber(ny, value, inside)
        return pos, inside>0

    def GetSimArea(self) -> npt.NDArray[np.float64]:
        """
        Get the box the mesh spans.

        Returns
        -------
        numpy.ndarray
            Shape (2, 3): the first and the last line in each direction, in
            drawing units.
        """
        bb = np.zeros([2,3])
        cdef double *_bb = self._ptr().GetSimArea()
        for n in range(3):
            bb[0,n] = _bb[2*n]
            bb[1,n] = _bb[2*n+1]
        return bb

    def IsValid(self) -> bool:
        """
        Check that the mesh has at least two lines in each direction.

        Returns
        -------
        bool
            True if it has.
        """
        return self._ptr().isValid()

RegisterWrapperFactory(GRID, CSRectGrid._from_address)
