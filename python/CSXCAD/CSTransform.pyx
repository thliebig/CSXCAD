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
Affine transformations (translate, rotate, scale, matrix) of primitives.

A primitive's transformation is applied to its coordinates; get it with
``prim.GetTransform()`` or add to it with ``prim.AddTransform(...)``.
"""

import numpy as np
from CSXCAD.ParameterObjects cimport ParameterSet
cimport CSXCAD.CSTransform
from CSXCAD.Utilities import CheckNyDir, CheckVec, _fmt
from libc.stdint cimport uintptr_t
import weakref
from CSXCAD.CSObject cimport CSDestructionCallback, wrapper_destroyed
from CSXCAD.CSObject cimport resolve_owner, TRANSFORM
from CSXCAD.Utilities import RegisterWrapperFactory

cdef class CSTransform:
    """
    An affine transformation, built from translations, rotations, scalings
    and matrices.

    Each operation is applied after the previous ones (post-multiply, the
    default), so their order matters: rotate then translate is not
    translate then rotate. `SetPreMultiply` reverses that for the
    operations that follow.

    Examples
    --------
    >>> from CSXCAD.CSTransform import CSTransform
    >>> tr = CSTransform()
    >>> tr.Translate([1, 0, 0])
    >>> tr.RotateAxis('z', 90)
    >>> tr.Transform([0, 0, 0]).round(6).tolist()
    [0.0, 1.0, 0.0]
    """
    _instances = weakref.WeakValueDictionary()
    """ Wrapper per live C++ instance, so that looking the same object up twice
    gives the same wrapper. Weak on purpose: a wrapper nobody holds any more must
    be collectable, otherwise it would keep its owner alive forever. """

    @staticmethod
    cdef fromPtr(_CSTransform  *ptr):
        if ptr == NULL:
            return None
        cdef CSTransform cls
        cls = CSTransform._instances.get(<uintptr_t>ptr, None)
        # an entry whose C++ object is already gone must not be handed out: the
        # weak reference only drops it once the wrapper itself dies
        if cls is not None and cls.thisptr != NULL:
            return cls
        cls = CSTransform(no_init=True)
        cls._SetPtr(ptr)
        return cls

    def __cinit__(self,  ParameterSet pset=None, no_init=False):
        if no_init==False:
            if pset is None:
                self.thisptr = new _CSTransform()
            else:
                self.thisptr = new _CSTransform(pset.thisptr)
            self._SetPtr(self.thisptr)
            self._ptr().SetAngleRadian()
        else:
            self.thisptr = NULL

    def __init__(self, pset: ParameterSet | None = None, no_init: bool = False):
        """
        Create an empty transformation, that is the identity.

        Parameters
        ----------
        pset : ParameterSet, optional
            Parameter set for values given as expressions.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """

    @staticmethod
    def _from_address(addr):
        """ Wrapper for the C++ instance at `addr`, \sa CSXCAD.Utilities """
        return CSTransform.fromPtr(<_CSTransform*><uintptr_t>addr)

    cdef _SetPtr(self, _CSTransform *ptr):
        if self.thisptr != NULL and self.thisptr != ptr:
            raise RuntimeError('Different C++ class pointer already assigned to python wrapper class!')
        self.thisptr = ptr
        CSTransform._instances[<uintptr_t>self.thisptr] = self
        self._owner = resolve_owner(self.thisptr)
        self.thisptr.SetDestructionCallback(<CSDestructionCallback>wrapper_destroyed,
                                           <void*>&self.thisptr)

    def __dealloc__(self):
        # A transform of a primitive or property belongs to it and can outlive
        # this wrapper; one made here, which nothing took over, dies with it.
        if self.thisptr != NULL:
            self.thisptr.SetDestructionCallback(NULL, NULL)
            if not self.thisptr.IsOwned():
                del self.thisptr

    cdef _CSTransform* _ptr(self) except NULL:
        """ Access the C++ instance, raising if it has already been destroyed.

        The C++ instance is owned by its CSPrimitives and can be destroyed while this
        wrapper is still referenced from python. \sa wrapper_destroyed
        """
        if self.thisptr == NULL:
            raise RuntimeError('wrapped C++ object of type {} has been deleted'.format(type(self).__name__))
        return self.thisptr

    def __repr__(self):
        if self.thisptr == NULL:
            return '<CSTransform, deleted>'
        if not self.HasTransform():
            return 'CSTransform(identity)'
        return f'CSTransform(matrix={_fmt(self.GetMatrix())})'

    def copy(self) -> CSTransform:
        """
        Return an independent copy of this transformation.

        Returns
        -------
        CSTransform
            The copy; changing it leaves this one alone.
        """
        cdef CSTransform obj = CSTransform(no_init=True)
        obj._SetPtr(new _CSTransform(self._ptr()))
        return obj

    def Reset(self) -> None:
        """
        Remove all operations, back to the identity.
        """
        self._ptr().Reset()

    def HasTransform(self) -> bool:
        """
        Check if any operation is set.

        Returns
        -------
        bool
            False for the identity.
        """
        return self._ptr().HasTransform()

    def Transform(self, coord: Vec3, invers: bool = False) -> npt.NDArray[np.float64]:
        """
        Apply the transformation to a coordinate.

        Parameters
        ----------
        coord : sequence of 3 floats
            The coordinate, in drawing units.
        invers : bool
            Apply the inverse transformation instead.

        Returns
        -------
        numpy.ndarray
            The transformed coordinate, shape (3,).
        """
        CheckVec(coord, 'coord')
        cdef double[3] d_coord
        cdef double[3] d_out
        for n in range(3):
            d_coord[n] = coord[n]

        if not invers:
            self._ptr().Transform(d_coord, d_out)
        else:
            self._ptr().InvertTransform(d_coord, d_out)
        out = np.zeros((3,))
        for n in range(3):
            out[n] = d_out[n]
        return out

    def GetMatrix(self) -> npt.NDArray[np.float64]:
        """
        Get the transformation as one affine matrix.

        Returns
        -------
        numpy.ndarray
            The 4x4 matrix, applied to column vectors ``[x, y, z, 1]``.
        """
        cdef double *d_mat = NULL
        d_mat = self._ptr().GetMatrix()
        mat = np.zeros([4,4])
        for n in range(4):
            for m in range(4):
                mat[n][m] = d_mat[4*n + m]

        return mat

    def GetTransformList(self) -> list[tuple[str, list[str]]]:
        """
        Get the operations one by one, in the order they were added, as
        written to the XML; easier to read than the combined matrix.

        Returns
        -------
        list of (str, list of str)
            Per operation its XML name (``'Translate'``, ``'Rotate_X'``,
            ``'Rotate_Origin'``, ``'Scale'``, ``'Matrix'``, ...) and its
            arguments as strings, values or parameter expressions; angles
            are in radians, as stored.

        Examples
        --------
        >>> from CSXCAD.CSTransform import CSTransform
        >>> tr = CSTransform()
        >>> tr.Translate([1, 2.5, 0])
        >>> tr.Scale(2)
        >>> tr.GetTransformList()
        [('Translate', ['1', '2.5', '0']), ('Scale', ['2'])]
        """
        cdef _CSTransform *ptr = self._ptr()
        return [(ptr.GetTransformName(n).decode('UTF-8'),
                 [a.decode('UTF-8') for a in ptr.GetTransformArguments(n)])
                for n in range(ptr.GetNumberOfTransforms())]

    def AddTransform(self, transform: str, *args: Any, **kw: Any) -> None:
        """
        Add an operation by its name.

        The name selects one of the methods below, which takes the remaining
        arguments; calling that method directly is the same.

        * ``'Translate'``: `vec`, see `Translate`
        * ``'RotateAxis'``: `ny`, `angle`, ``deg=True``, see `RotateAxis`
        * ``'RotateOrigin'``: `vec`, `angle`, ``deg=True``, see `RotateOrigin`
        * ``'Scale'``: `scale`, a float or three, see `Scale`
        * ``'Matrix'``: `mat`, a 4x4 matrix, see `SetMatrix`

        All take ``concatenate=True`` as well.

        Parameters
        ----------
        transform : str
            The operation, see above.
        *args, **kw
            Its arguments, see above.

        Raises
        ------
        TypeError
            If `transform` is not a str.
        ValueError
            If `transform` is not one of the names above.

        Examples
        --------
        A translation, then a rotation by 30 degrees around the z-axis:

        >>> from CSXCAD.CSTransform import CSTransform
        >>> tr = CSTransform()
        >>> tr.AddTransform('Translate', [10, 4, 6])
        >>> tr.AddTransform('RotateAxis', 'z', 30)

        A rotation by pi/3 around the axis [1, 1, 0]:

        >>> import numpy as np
        >>> tr = CSTransform()
        >>> tr.AddTransform('RotateOrigin', [1, 1, 0], np.pi/3, deg=False)
        """
        if not isinstance(transform, str):
            raise TypeError(f'AddTransform: the transformation name must be a str, got {type(transform).__name__}: {transform!r}')
        if transform == 'RotateAxis':
            self.RotateAxis(*args, **kw)
        elif transform == 'RotateOrigin':
            self.RotateOrigin(*args, **kw)
        elif transform == 'Translate':
            self.Translate(*args, **kw)
        elif transform  == 'Scale':
            self.Scale(*args, **kw)
        elif transform  in ['Matrix', 'SetMatrix']:
            self.SetMatrix(*args, **kw)
        else:
            raise ValueError(f'AddTransform: unknown transformation {transform!r}, use one of '
                             "'Translate', 'RotateAxis', 'RotateOrigin', 'Scale', 'Matrix'")

    def Translate(self, vec: Vec3, concatenate: bool = True) -> None:
        """
        Add a translation.

        Parameters
        ----------
        vec : sequence of 3 floats
            The translation, in drawing units.
        concatenate : bool
            Apply it after the operations so far (True), or replace them.
        """
        CheckVec(vec, 'vec')
        cdef double[3] d_vec;
        for n in range(3):
            d_vec[n] = vec[n]
        self._ptr().Translate(d_vec, concatenate)


    def SetMatrix(self, mat: npt.ArrayLike, concatenate: bool = True) -> None:
        """
        Add an affine transformation given as a matrix.

        Parameters
        ----------
        mat : array_like
            Invertible 4x4 matrix, applied to column vectors ``[x, y, z, 1]``.
        concatenate : bool
            Apply it after the operations so far (True), or replace them.

        Raises
        ------
        ValueError
            If `mat` is not 4x4.
        """
        mat = np.array(mat)
        if mat.shape != (4,4):
            raise ValueError(f'SetMatrix: the matrix must have shape (4, 4), got {mat.shape}')
        cdef double[16] d_mat;
        for n in range(4):
            for m in range(4):
                d_mat[4*n + m] = mat[n][m]
        self._ptr().SetMatrix(d_mat, concatenate)

    def RotateOrigin(self, vec: Vec3, angle: float, deg: bool = True, concatenate: bool = True) -> None:
        """
        Add a rotation around an axis through the origin.

        Parameters
        ----------
        vec : sequence of 3 floats
            Direction of the axis.
        angle : float
            Rotation angle, right-handed around `vec`.
        deg : bool
            `angle` is in degrees (True) or radians.
        concatenate : bool
            Apply it after the operations so far (True), or replace them.
        """
        CheckVec(vec, 'vec')
        cdef double[3] d_vec;
        for n in range(3):
            d_vec[n] = vec[n]
        if deg:
            angle = np.deg2rad(angle)
        self._ptr().RotateOrigin(d_vec, angle, concatenate)

    def RotateAxis(self, ny: Direction, angle: float, deg: bool = True, concatenate: bool = True) -> None:
        """
        Add a rotation around the x-, y- or z-axis.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The axis: 0/1/2 or ``'x'``/``'y'``/``'z'``.
        angle : float
            Rotation angle, right-handed around the axis.
        deg : bool
            `angle` is in degrees (True) or radians.
        concatenate : bool
            Apply it after the operations so far (True), or replace them.
        """
        ny = CheckNyDir(ny)
        if deg:
            angle = np.deg2rad(angle)
        self._ptr().RotateXYZ(ny, angle, concatenate)

    def Scale(self, scale: Scalar3, bool concatenate=True) -> None:
        """
        Add a scaling, around the origin.

        Parameters
        ----------
        scale : float or sequence of 3 floats
            One factor for all directions, or one per direction.
        concatenate : bool
            Apply it after the operations so far (True), or replace them.
        """
        cdef double[3] d_scale;
        if np.ndim(scale) == 0:
            d_scale[0] = scale
            self._ptr().Scale(d_scale[0], concatenate)
            return

        CheckVec(scale, 'scale')
        for n in range(3):
            d_scale[n] = scale[n]
        self._ptr().Scale(d_scale, concatenate)

    def SetPreMultiply(self) -> None:
        """
        Apply the operations added from now on before the existing ones.
        """
        self._ptr().SetPreMultiply()

    def SetPostMultiply(self) -> None:
        """
        Apply the operations added from now on after the existing ones (the
        default).
        """
        self._ptr().SetPostMultiply()

RegisterWrapperFactory(TRANSFORM, CSTransform._from_address)
