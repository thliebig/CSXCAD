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
The structure, :class:`ContinuousStructure`: a model's properties, their
primitives, the mesh and the background material.

Examples
--------
>>> from CSXCAD import ContinuousStructure
>>> csx = ContinuousStructure()
>>> metal = csx.AddMetal('metal')                 # a property: what
>>> box = metal.AddBox([0, 0, 0], [10, 10, 10])   # a primitive: where
>>> grid = csx.GetGrid()                          # the mesh
>>> grid.AddLine('x', [-20, 0, 20])
>>> grid.SmoothMeshLines('x', 2.5)
>>> grid.GetQtyLines('x')
17
"""

cimport CSXCAD.CSXCAD
from CSXCAD.CSXCAD cimport _CSBackgroundMaterial

from libc.stdint cimport uintptr_t
import weakref
from CSXCAD.CSObject cimport CSDestructionCallback, wrapper_destroyed
from CSXCAD.CSObject cimport resolve_owner, STRUCTURE, BACKGROUNDMATERIAL
from CSXCAD.Utilities import RegisterWrapperFactory, CheckVec, _fmt

from CSXCAD.CSProperties import CSPropMaterial, CSPropExcitation
from CSXCAD.CSProperties import CSPropMetal, CSPropConductingSheet
from CSXCAD.CSProperties import CSPropLumpedElement, CSPropProbeBox, CSPropDumpBox, CSPropAbsorbingBC
from CSXCAD.CSProperties import CSPropDiscMaterial
from CSXCAD.CSPrimitives import CSPrimPoint, CSPrimBox, CSPrimCylinder, CSPrimCylindricalShell
from CSXCAD.CSPrimitives import CSPrimSphere, CSPrimSphericalShell
from CSXCAD.CSPrimitives import CSPrimPolygon, CSPrimLinPoly, CSPrimRotPoly
from CSXCAD.CSPrimitives import CSPrimCurve, CSPrimWire
from CSXCAD.CSPrimitives import CSPrimPolyhedron, CSPrimPolyhedronReader
cimport CSXCAD.CSProperties as c_CSProperties
cimport CSXCAD.CSRectGrid   as c_CSRectGrid
from CSXCAD.CSProperties import CSProperties
from CSXCAD.ParameterObjects import ParameterSet

from CSXCAD.SmoothMeshLines import SmoothMeshLines

from pathlib import Path


cdef class CSBackgroundMaterial:
    """
    The material of the space outside all properties: relative
    permittivity, relative permeability, electric conductivity (S/m) and
    magnetic conductivity (Ohm/m), vacuum unless set.

    Get it with ``csx.GetBackgroundMaterial()``; it cannot be created
    itself.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> bg = ContinuousStructure().GetBackgroundMaterial()
    >>> bg.SetEpsilon(2.0)
    >>> bg.GetEpsilon()
    2.0
    """
    _instances = weakref.WeakValueDictionary()
    """ Wrapper per live C++ instance, so that looking the same object up twice
    gives the same wrapper. Weak on purpose: a wrapper nobody holds any more must
    be collectable, otherwise it would keep its owner alive forever. """

    @staticmethod
    cdef fromPtr(_CSBackgroundMaterial *ptr):
        if ptr == NULL:
            return None
        obj = CSBackgroundMaterial._instances.get(<uintptr_t>ptr, None)
        # an entry whose C++ object is already gone must not be handed out: the
        # weak reference only drops it once the wrapper itself dies
        if obj is not None and (<CSBackgroundMaterial>obj).thisptr != NULL:
            return obj
        cdef CSBackgroundMaterial new_obj = CSBackgroundMaterial.__new__(CSBackgroundMaterial)
        new_obj._SetPtr(ptr)
        return new_obj

    @staticmethod
    def _from_address(addr):
        """ Wrapper for the C++ instance at `addr`, \sa CSXCAD.Utilities """
        return CSBackgroundMaterial.fromPtr(<_CSBackgroundMaterial*><uintptr_t>addr)

    cdef _SetPtr(self, _CSBackgroundMaterial *ptr):
        self.thisptr = ptr
        CSBackgroundMaterial._instances[<uintptr_t>self.thisptr] = self
        self._owner = resolve_owner(self.thisptr)
        self.thisptr.SetDestructionCallback(<CSDestructionCallback>wrapper_destroyed,
                                           <void*>&self.thisptr)

    def __dealloc__(self):
        # the background material is a member of the ContinuousStructure
        if self.thisptr != NULL:
            self.thisptr.SetDestructionCallback(NULL, NULL)

    cdef _CSBackgroundMaterial* _ptr(self) except NULL:
        """ Access the C++ instance, raising if it has already been destroyed.

        The C++ instance is a member of the ContinuousStructure and dies with
        it, while this wrapper may still be referenced from python.
        """
        if self.thisptr == NULL:
            raise RuntimeError('wrapped C++ object of type {} has been deleted'.format(type(self).__name__))
        return self.thisptr

    def __cinit__(self):
        self.thisptr = NULL

    def __init__(self):
        """
        Not to be called: get the background material with
        ``csx.GetBackgroundMaterial()``.

        Raises
        ------
        TypeError
            Always.
        """
        raise TypeError('CSBackgroundMaterial cannot be instantiated directly; use ContinuousStructure.GetBackgroundMaterial()')

    def __repr__(self):
        if self.thisptr == NULL:
            return '<CSBackgroundMaterial, deleted>'
        return (f'CSBackgroundMaterial(epsilon={_fmt(self.GetEpsilon())}, mue={_fmt(self.GetMue())}, '
                f'kappa={_fmt(self.GetKappa())}, sigma={_fmt(self.GetSigma())})')

    def GetEpsilon(self) -> float:
        """
        Get the relative permittivity.

        Returns
        -------
        float
            The relative permittivity.
        """
        return self._ptr().GetEpsilon()

    def SetEpsilon(self, val: float) -> None:
        """
        Set the relative permittivity.

        Parameters
        ----------
        val : float
            The relative permittivity.
        """
        self._ptr().SetEpsilon(val)

    def GetMue(self) -> float:
        """
        Get the relative permeability.

        Returns
        -------
        float
            The relative permeability.
        """
        return self._ptr().GetMue()

    def SetMue(self, val: float) -> None:
        """
        Set the relative permeability.

        Parameters
        ----------
        val : float
            The relative permeability.
        """
        self._ptr().SetMue(val)

    def GetKappa(self) -> float:
        """
        Get the electric conductivity.

        Returns
        -------
        float
            The conductivity, in S/m.
        """
        return self._ptr().GetKappa()

    def SetKappa(self, val: float) -> None:
        """
        Set the electric conductivity.

        Parameters
        ----------
        val : float
            The conductivity, in S/m.
        """
        self._ptr().SetKappa(val)

    def GetSigma(self) -> float:
        """
        Get the (artificial) magnetic conductivity.

        Returns
        -------
        float
            The magnetic conductivity, in Ohm/m.
        """
        return self._ptr().GetSigma()

    def SetSigma(self, val: float) -> None:
        """
        Set the (artificial) magnetic conductivity.

        Parameters
        ----------
        val : float
            The magnetic conductivity, in Ohm/m.
        """
        self._ptr().SetSigma(val)

    def Reset(self) -> None:
        """
        Reset to vacuum.
        """
        self._ptr().Reset()


cdef class ContinuousStructure:
    """
    A model: properties (what things are), their primitives (where they
    are), a rectilinear mesh and the background material.

    Create the properties with the ``Add...`` methods, e.g. `AddMetal`,
    `AddMaterial`, `AddExcitation`; create their primitives with the
    ``Add...`` methods of the property, e.g. ``metal.AddBox(start,
    stop)``. Coordinates are in drawing units, which the mesh's delta unit
    gives in metres (`DefineGrid`); where primitives overlap, the higher
    priority wins. `Write2XML` and `ReadFromXML` save and load the model.

    Examples
    --------
    A copper strip on a substrate, meshed, queried and saved:

    >>> from CSXCAD import ContinuousStructure
    >>> csx = ContinuousStructure()
    >>> substrate = csx.AddMaterial('FR4', epsilon=4.3)
    >>> copper = csx.AddMetal('copper')
    >>> box = substrate.AddBox([-20, -10, 0], [20, 10, 1.6], priority=0)
    >>> strip = copper.AddBox([-20, -1.5, 1.6], [20, 1.5, 1.6], priority=10)
    >>> grid = csx.DefineGrid({'x': [-20, 20], 'y': [-10, -1.5, 1.5, 10], 'z': [0, 1.6]},
    ...                       unit=1e-3, smooth_mesh_res=0.5)
    >>> csx.GetPropertyByCoordPriority([0, 0, 1.6]).GetName()
    'copper'
    >>> csx.Write2XML('microstrip.xml')
    True
    """
    _instances = weakref.WeakValueDictionary()
    """ Wrapper per live C++ instance, so that an owned object and a borrowed
    lookup of it share one wrapper -- which matters because only the owning
    wrapper deletes the C++ instance, and everything owned by the structure
    keeps a reference to it. Weak, \sa CSProperties._instances """

    def __cinit__(self, *, CoordSystem=None, cs_type=None, no_init=False):
        self.no_init = no_init
        if no_init:
            # wrapping a C++ structure owned by someone else, \sa fromPtr
            self.thisptr = NULL
            return

        self._SetPtr(new _ContinuousStructure())

        if CoordSystem is not None:
            self.SetMeshType(CoordSystem)
        elif cs_type is not None:
            self.SetMeshType(cs_type)

    def __init__(self, *, CoordSystem: CoordSystemType | None = None, cs_type: CoordSystemType | None = None, no_init: bool = False):
        """
        Create an empty structure.

        Parameters
        ----------
        CoordSystem : {0, 1} or CoordinateSystem, optional
            0 for Cartesian (the default), 1 for cylindrical coordinates
            (r, a, z), for the mesh and the primitives.
        cs_type : {0, 1} or CoordinateSystem, optional
            The same as `CoordSystem`, an older name.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """

    @staticmethod
    cdef fromPtr(_ContinuousStructure *ptr):
        """ Wrap an existing C++ structure that is owned and deleted elsewhere. """
        if ptr == NULL:
            return None
        csx = ContinuousStructure._instances.get(<uintptr_t>ptr, None)
        # an entry whose C++ object is already gone must not be handed out: the
        # weak reference only drops it once the wrapper itself dies
        if csx is not None and (<ContinuousStructure>csx).thisptr != NULL:
            return csx
        cdef ContinuousStructure new_csx = ContinuousStructure(no_init=True)
        new_csx._SetPtr(ptr)
        return new_csx

    @staticmethod
    def _from_address(addr):
        """ Wrapper for the C++ instance at `addr`, \sa CSXCAD.Utilities """
        return ContinuousStructure.fromPtr(<_ContinuousStructure*><uintptr_t>addr)

    cdef _SetPtr(self, _ContinuousStructure *ptr):
        self.thisptr = ptr
        ContinuousStructure._instances[<uintptr_t>self.thisptr] = self
        ptr.SetDestructionCallback(<CSDestructionCallback>wrapper_destroyed,
                                   <void*>&self.thisptr)

    def __dealloc__(self):
        if self.thisptr != NULL:
            # drop the hook before deleting, it must not notify a dying wrapper
            self.thisptr.SetDestructionCallback(NULL, NULL)
            # delete only what we created and what nobody else claimed: a solver
            # taking the structure over will destroy it itself
            if not self.no_init and not self.thisptr.IsOwned():
                del self.thisptr

    cdef _ContinuousStructure* _ptr(self) except NULL:
        """ Access the C++ instance, raising if it has already been destroyed. """
        if self.thisptr == NULL:
            raise RuntimeError('wrapped C++ object of type {} has been deleted'.format(type(self).__name__))
        return self.thisptr

    def __repr__(self):
        if self.thisptr == NULL:
            return '<ContinuousStructure, deleted>'
        grid = self.GetGrid()
        lines = 'x'.join(str(grid.GetQtyLines(n)) for n in range(3))
        items = [f'properties={self.GetQtyProperties()}', f'primitives={self.GetQtyPrimitives()}',
                 f'grid={lines}', f'unit={_fmt(grid.GetDeltaUnit())}']
        if self.GetCoordInputType() == 1:
            items.append('CoordSystem=1')
        return f'ContinuousStructure({", ".join(items)})'

    def __str__(self):
        """ The whole model as a tree: properties, their primitives, the mesh. """
        if self.thisptr == NULL:
            return repr(self)
        out = [repr(self)]
        bg = self.GetBackgroundMaterial()
        if (bg.GetEpsilon(), bg.GetMue(), bg.GetKappa(), bg.GetSigma()) != (1, 1, 0, 0):
            out.append('  ' + repr(bg))
        for prop in self.GetAllProperties():
            out.append('  ' + repr(prop))
            n_prim = prop.GetQtyPrimitives()
            for n in range(min(n_prim, 10)):
                out.append('    ' + prop.GetPrimitive(n)._repr(False))
            if n_prim > 10:
                out.append(f'    ... and {n_prim - 10} more')
        out.append('  ' + repr(self.GetGrid()))
        return '\n'.join(out)

    def Update(self) -> str:
        """
        Evaluate all values of all properties and primitives, and check
        them.

        Returns
        -------
        str
            The errors found, empty if there are none.
        """
        return self._ptr().Update().decode('UTF-8')

    def Clear(self) -> None:
        """
        Remove all properties, primitives and mesh lines.
        """
        return self._ptr().clear()

    Reset=Clear

    def Write2XML(self, file: PathLike) -> bool:
        """
        Save the model as XML.

        Parameters
        ----------
        file : str or os.PathLike
            The file; its directory must exist.

        Returns
        -------
        bool
            True on success.

        Raises
        ------
        FileNotFoundError
            If the directory does not exist.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> csx = ContinuousStructure()
        >>> box = csx.AddMetal('pec').AddBox([0, 0, 0], [1, 1, 1])
        >>> csx.Write2XML('model.xml')
        True
        """
        file = Path(file) # Check that whatever we receive can be interpreted as a path.
        if not file.parent.is_dir():
            raise FileNotFoundError(f'Directory in which file is to be saved does not exist. ')
        return self._ptr().Write2XML(str(file).encode('UTF-8'))

    def ReadFromXML(self, fn: PathLike) -> str:
        """
        Load a model from XML, replacing this one.

        Parameters
        ----------
        fn : str or os.PathLike
            The file.

        Returns
        -------
        str
            The errors, empty on success.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> csx = ContinuousStructure()
        >>> box = csx.AddMetal('pec').AddBox([0, 0, 0], [1, 1, 1])
        >>> csx.Write2XML('model.xml')
        True
        >>> loaded = ContinuousStructure()
        >>> loaded.ReadFromXML('model.xml')
        ''
        >>> [p.GetName() for p in loaded.GetAllProperties()]
        ['pec']
        """
        return self._ptr().ReadFromXML(str(Path(fn)).encode('UTF-8')).decode('UTF-8')

    def GetParameterSet(self) -> ParameterSet:
        """
        Get the parameter set of the structure, e.g. to create a property
        with its constructor.

        Returns
        -------
        ParameterSet
            The parameter set.
        """
        return ParameterSet.fromPtr(self._ptr().GetParameterSet())

    def GetGrid(self) -> CSRectGrid:
        """
        Get the mesh.

        Returns
        -------
        CSRectGrid
            The mesh; changing it changes the structure's.
        """
        return CSRectGrid.fromPtr(self._ptr().GetGrid())

    def GetBackgroundMaterial(self) -> CSBackgroundMaterial:
        """
        Get the background material, the material outside all properties.

        Returns
        -------
        CSBackgroundMaterial
            The background material; vacuum unless set.
        """
        return CSBackgroundMaterial.fromPtr(self._ptr().GetBackgroundMaterial())

    @property
    def grid(self) -> CSRectGrid:
        """The mesh, the same as `GetGrid()`."""
        return self.GetGrid()

    def SetMeshType(self, cs_type: CoordSystemType) -> None:
        """
        Set the coordinate system of the mesh and the primitives.

        Parameters
        ----------
        cs_type : {0, 1} or CoordinateSystem
            0 for Cartesian, 1 for cylindrical coordinates (r, a, z).
        """
        grid = self.GetGrid()
        grid.SetMeshType(cs_type)
        self._ptr().SetCoordInputType(cs_type)

    def GetCoordInputType(self) -> CoordinateSystem:
        """
        Get the coordinate system of the primitives.

        Returns
        -------
        CoordinateSystem
            ``CARTESIAN`` (0) or ``CYLINDRICAL`` (1).
        """
        return self._ptr().GetCoordInputType()

    def DefineGrid(self, mesh: Mapping[Any, Lines], unit: float, smooth_mesh_res: float | None = None) -> CSRectGrid:
        """
        Set the mesh in one go, replacing the lines there.

        Parameters
        ----------
        mesh : dict
            Lines per direction, e.g. ``{'x': [...], 'y': [...], 'z':
            [...]}``, in drawing units; the keys are directions as for
            :meth:`CSRectGrid.SetLines`.
        unit : float
            The drawing unit in m, e.g. 1e-3 for mm.
        smooth_mesh_res : float, optional
            Fill in lines so that no cell is larger than this, in drawing
            units, see :func:`CSXCAD.SmoothMeshLines.SmoothMeshLines`.

        Returns
        -------
        CSRectGrid
            The mesh.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> grid = ContinuousStructure().DefineGrid({'x': [0, 10], 'y': [0, 5], 'z': [0, 1]}, unit=1e-3, smooth_mesh_res=1)
        >>> grid.GetQtyLines('x'), grid.GetDeltaUnit()
        (11, 0.001)
        """
        grid = self.GetGrid()
        grid.Clear()
        if smooth_mesh_res is not None:
            mesh = {k: SmoothMeshLines(mesh[k], smooth_mesh_res) for k in mesh}

        for k in mesh:
            grid.SetLines(k, mesh[k])

        grid.SetDeltaUnit(unit)
        return grid

    def GetQtyProperties(self) -> int:
        """
        Get the number of properties.

        Returns
        -------
        int
            The number of properties.
        """
        return self._ptr().GetQtyProperties()

    def GetQtyPrimitives(self, prop_type: int = c_CSProperties.ANY) -> int:
        """
        Get the number of primitives.

        Parameters
        ----------
        prop_type : int
            Count only those of properties of this type, e.g.
            ``PropertyType.METAL`` of :mod:`CSXCAD.CSProperties`; all by
            default.

        Returns
        -------
        int
            The number of primitives.
        """
        return self._ptr().GetQtyPrimitives(prop_type)

    def AddMaterial(self, name: str, *, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, color: Color | None = None, alpha: int = 255) -> CSPropMaterial:
        """
        Add a material. A value given as a float holds for all directions,
        three values that differ make the material anisotropic.

        Parameters
        ----------
        name : str
            The name of the property.
        epsilon, mue : float or sequence of 3 floats, optional
            Relative permittivity and permeability; 1 if not given.
        kappa : float or sequence of 3 floats, optional
            Electric conductivity, in S/m, e.g. 56e6 for copper; 0 if not
            given.
        sigma : float or sequence of 3 floats, optional
            Magnetic conductivity, in Ohm/m; 0 if not given.
        density : float, optional
            Density, in kg/m^3.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropMaterial
            The new material; add its primitives with e.g. ``AddBox``.

        Raises
        ------
        TypeError
            If `name` is not a str.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> fr4 = ContinuousStructure().AddMaterial('FR4', epsilon=4.3, kappa=1e-3)
        >>> fr4.GetMaterialProperty('kappa')
        0.001
        """
        if not isinstance(name, str):
            raise TypeError(f'`name` must be a str, received object of type {type(name)}. ')
        return self.__CreateProperty('Material', name, epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density, color=color, alpha=alpha)

    def AddDiscMaterial(self, name: str, *, filename: str | None = None, filetype: int | None = None, scale: float | None = None, use_db_background: bool | None = None, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, color: Color | None = None, alpha: int = 255) -> CSPropDiscMaterial:
        """
        Add a discrete material, read from an HDF5 voxel file.

        Parameters
        ----------
        name : str
            The name of the property.
        filename : str, optional
            The HDF5 file, see :class:`CSPropDiscMaterial`.
        filetype : int, optional
            0 for HDF5, the only format.
        scale : float, optional
            Factor from the file's mesh to drawing units; 1 if not given.
        use_db_background : bool, optional
            Index 0 is a material from the file (True, the default), not
            the background.
        epsilon, mue, kappa, sigma, density : optional
            Values of the material itself, see `AddMaterial`.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropDiscMaterial
            The new material; add the primitive that bounds it with e.g.
            ``AddBox``.
        """
        return self.__CreateProperty('DiscMaterial', name, filename=filename, filetype=filetype, scale=scale, use_db_background=use_db_background, epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density, color=color, alpha=alpha)

    def AddAbsorbingBC(self, name: str, *, NormalSignPositive: bool | None = None, PhaseVelocity: float | None = None, AbsorbingBoundaryType: Literal[0, 1, 2] | ABCtype | None = None, color: Color | None = None, alpha: int = 255) -> CSPropAbsorbingBC:
        """
        Add a local absorbing boundary, on a sheet.

        Parameters
        ----------
        name : str
            The name of the property.
        NormalSignPositive : bool, optional
            The wave leaves in the positive (True) or the negative direction
            of the sheet's normal.
        PhaseVelocity : float, optional
            Phase velocity of the wave to absorb, in m/s; the speed of
            light in vacuum by default.
        AbsorbingBoundaryType : {0, 1, 2} or ABCtype, optional
            1 for Mur first order, 2 for Mur first order with super
            absorption.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropAbsorbingBC
            The new boundary; add its sheet with ``AddBox``.
        """
        return self.__CreateProperty('AbsorbingBC', name, NormalSignPositive=NormalSignPositive, PhaseVelocity=PhaseVelocity, AbsorbingBoundaryType=AbsorbingBoundaryType, color=color, alpha=alpha)

    def AddLumpedElement(self, name: str, *, R: float | None = None, L: float | None = None, C: float | None = None, ny: Direction | None = None, caps: bool | None = None, LEtype: Literal[0, 1] | LEtype | None = None, color: Color | None = None, alpha: int = 255) -> CSPropLumpedElement:
        """
        Add a lumped element: R, L and C along a direction.

        Parameters
        ----------
        name : str
            The name of the property.
        R : float, optional
            Resistance, in Ohm.
        L : float, optional
            Inductance, in H.
        C : float, optional
            Capacitance, in F.
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}, optional
            The direction of the element.
        caps : bool, optional
            Add a metal plate at each end.
        LEtype : {0, 1} or LEtype, optional
            0 to put R, L and C in parallel (the default), 1 in series.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropLumpedElement
            The new element; add its box with ``AddBox``.

        Examples
        --------
        A 50 Ohm resistor along z:

        >>> from CSXCAD import ContinuousStructure
        >>> res = ContinuousStructure().AddLumpedElement('R1', R=50, ny='z', caps=True)
        >>> box = res.AddBox([0, 0, 0], [1, 1, 2])
        >>> res.GetResistance(), res.GetDirection()
        (50.0, 2)
        """
        return self.__CreateProperty('LumpedElement', name, R=R, L=L, C=C, ny=ny, caps=caps, LEtype=LEtype, color=color, alpha=alpha)

    def AddMetal(self, name: str, *, seamless: bool | None = None, color: Color | None = None, alpha: int = 255) -> CSPropMetal:
        """
        Add a metal, a perfect electric conductor (PEC). For a conductor with
        finite conductivity see `AddConductingSheet`, or `AddMaterial` with
        `kappa`.

        Parameters
        ----------
        name : str
            The name of the property.
        seamless : bool, optional
            True: the surface has no gaps when it is meshed, what is connected
            stays connected; a sheet stays open at its rim, a solid is closed.
            False: gaps are accepted. None, the default: up to the solver.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropMetal
            The new metal; add its primitives with e.g. ``AddBox``.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> pec = ContinuousStructure().AddMetal('pec')
        >>> plate = pec.AddBox([0, 0, 0], [10, 10, 0])   # a sheet: zero thickness
        >>> pec.GetQtyPrimitives()
        1
        """
        return self.__CreateProperty('Metal', name, seamless=seamless, color=color, alpha=alpha)

    def AddConductingSheet(self, name: str, *, conductivity: float | None = None, thickness: float | None = None, roughness: float | None = None, seamless: bool | None = None, color: Color | None = None, alpha: int = 255) -> CSPropConductingSheet:
        """
        Add a conductor with finite conductivity, e.g. copper. For a perfect
        conductor see `AddMetal`; `AddMaterial` with `kappa` describes a
        conductor with finite conductivity too, as a lossy medium.

        Parameters
        ----------
        name : str
            The name of the property.
        conductivity : float, optional
            Conductivity, in S/m, e.g. 56e6 for copper.
        thickness : float, optional
            Thickness of 2D primitives, which have none of their own, in m,
            e.g. 18e-6. A solver may use it for bodies thinner than the mesh,
            too.
        roughness : float, optional
            Surface roughness, the rms height of the surface profile (Rq),
            in m, e.g. 1e-6; 0, the default, is a smooth surface. For a
            Gaussian profile Rq = sqrt(pi/2)*Ra, about 1.25*Ra; Rz has no
            fixed relation to Rq. How it is modelled, if at all, is up to
            the solver.
        seamless : bool, optional
            True: the surface has no gaps when it is meshed, what is connected
            stays connected; a sheet stays open at its rim, a solid is closed.
            False: gaps are accepted. None, the default: up to the solver.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropConductingSheet
            The new conductor; add its primitives with e.g. ``AddBox``.
        """
        return self.__CreateProperty('ConductingSheet', name, conductivity=conductivity, thickness=thickness, roughness=roughness, seamless=seamless, color=color, alpha=alpha)

    def AddExcitation(self, name: str, exc_type: int, exc_val: Vec3, *, delay: float | None = None, weight_file: str | None = None, color: Color | None = None, alpha: int = 255) -> CSPropExcitation:
        """
        Add an excitation, a field source.

        Parameters
        ----------
        name : str
            The name of the property.
        exc_type : int
            The excitation type; its meaning is the solver's, see
            :class:`CSPropExcitation`.
        exc_val : sequence of 3 floats
            The excitation vector, the amplitude per direction.
        delay : float, optional
            Delay of the excitation signal, in s.
        weight_file : str, optional
            An HDF5 file with the spatial weighting.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropExcitation
            The new excitation; add its primitives with e.g. ``AddBox``.
        """
        return self.__CreateProperty('Excitation', name, exc_type=exc_type, exc_val=exc_val, delay=delay, weight_file=weight_file, color=color, alpha=alpha)

    def AddProbe(self, name: str, p_type: int, *, weight: float | None = None, norm_dir: int | None = None, frequency: float | Lines | None = None, mode_function: Sequence[str] | None = None, over_sampling: int | None = None, color: Color | None = None, alpha: int = 255) -> CSPropProbeBox:
        """
        Add a probe, a quantity the solver records.

        Parameters
        ----------
        name : str
            The name of the property; the solver names its output after it.
        p_type : int
            The probe type; its meaning is the solver's, see
            :class:`CSPropProbeBox`.
        weight : float, optional
            Factor the result is multiplied with; 1 if not given.
        norm_dir : int, optional
            Normal direction 0, 1 or 2, for a current probe whose box is not
            a sheet.
        frequency : float or sequence of floats, optional
            Frequencies to record in the frequency domain, in Hz.
        mode_function : sequence of 3 str, optional
            Mode function per direction, for mode matching.
        over_sampling : int, optional
            Oversampling factor; its meaning is the solver's.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropProbeBox
            The new probe; add its primitive with e.g. ``AddBox``.
        """
        return self.__CreateProperty('ProbeBox', name, p_type=p_type, weight=weight, norm_dir=norm_dir, frequency=frequency, mode_function=mode_function, over_sampling=over_sampling, color=color, alpha=alpha)

    def AddDump(self, name: str, *, dump_type: int | None = None, dump_mode: int | None = None, file_type: int | None = None, opt_resolution: Vec3 | None = None, sub_sampling: Sequence[int] | None = None, frequency: float | Lines | None = None, p_type: int | None = None, weight: float | None = None, norm_dir: int | None = None, mode_function: Sequence[str] | None = None, over_sampling: int | None = None, color: Color | None = None, alpha: int = 255) -> CSPropDumpBox:
        """
        Add a field dump: the solver writes fields to files.

        Parameters
        ----------
        name : str
            The name of the property; the solver names the files after it.
        dump_type : int, optional
            What to dump; its meaning is the solver's, see
            :class:`CSPropDumpBox`.
        dump_mode : int, optional
            Interpolation, see :class:`CSPropDumpBox`.
        file_type : int, optional
            File format, see :class:`CSPropDumpBox`.
        opt_resolution : sequence of 3 floats, optional
            Resolution of the dump per direction, in drawing units, instead
            of the mesh.
        sub_sampling : sequence of 3 int, optional
            Dump only every n-th mesh line per direction.
        frequency : float or sequence of floats, optional
            Frequencies to dump, in Hz, for the frequency domain types.
        p_type, weight, norm_dir, mode_function, over_sampling : optional
            As for `AddProbe`.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.

        Returns
        -------
        CSPropDumpBox
            The new dump; add its box with ``AddBox``.
        """
        return self.__CreateProperty('DumpBox', name, dump_type=dump_type, dump_mode=dump_mode, file_type=file_type, opt_resolution=opt_resolution, sub_sampling=sub_sampling, frequency=frequency, p_type=p_type, weight=weight, norm_dir=norm_dir, mode_function=mode_function, over_sampling=over_sampling, color=color, alpha=alpha)

    def __CreateProperty(self, type_str:str, name:str, **kw):
        pset = self.GetParameterSet()
        prop = CSProperties.fromTypeName(type_str, pset, **kw)
        if prop is None:
            raise ValueError(f'Unknown property type: {type_str}')
        prop.SetName(name)
        self.AddProperty(prop)
        return prop

    def AddProperty(self, CSProperties prop) -> None:
        """
        Add a property created with its constructor, e.g. a
        :class:`CSPropLorentzMaterial`.

        The structure takes the property over. It returns None: keep using
        `prop`.

        Parameters
        ----------
        prop : CSProperties
            The property.
        """
        self._ptr().AddProperty(prop.thisptr)
        # C++ ownership just changed, so the wrapper has to pick it up
        prop._owner = resolve_owner(prop.thisptr)

    def RemoveProperty(self, CSProperties prop) -> None:
        """
        Take a property out of the structure, without deleting it.

        Parameters
        ----------
        prop : CSProperties
            The property.
        """
        self._ptr().RemoveProperty(prop.thisptr)
        # C++ ownership just changed, so the wrapper has to pick it up
        prop._owner = resolve_owner(prop.thisptr)

    def DeleteProperty(self, CSProperties prop) -> None:
        """
        Delete a property and its primitives; `prop` cannot be used after.

        Parameters
        ----------
        prop : CSProperties
            The property.
        """
        self._ptr().DeleteProperty(prop.thisptr)

    def GetProperty(self, index: int) -> CSProperties:
        """
        Get one property.

        Parameters
        ----------
        index : int
            Index of the property, from 0 in the order they were added.

        Returns
        -------
        CSProperties
            The property, of its own class (e.g. CSPropMetal).

        Raises
        ------
        IndexError
            If `index` is out of range.
        """
        if index<0 or index >=self.GetQtyProperties():
            raise IndexError(f'property index {index} out of range for {self.GetQtyProperties()} properties')
        return self._GetProperty(index)

    cdef _GetProperty(self, int index):
        cdef _CSProperties* _prop
        _prop = self._ptr().GetProperty(index)
        return CSProperties.fromPtr(_prop)

    def GetAllProperties(self) -> list[CSProperties]:
        """
        Get all properties.

        Returns
        -------
        list of CSProperties
            The properties, each of its own class, in the order they were
            added.
        """
        props = []
        for n in range(self.GetQtyProperties()):
            props.append(self._GetProperty(n))
        return props

    def GetPropertiesByName(self, name: str) -> list[CSProperties]:
        """
        Get the properties with a name.

        Parameters
        ----------
        name : str
            The name.

        Returns
        -------
        list of CSProperties
            The properties of that name; names need not be unique.
        """
        return self.__GetPropertiesByName(name.encode('UTF-8'))

    cdef __GetPropertiesByName(self, string name):
        cdef vector[_CSProperties*] vprop
        vprop = self._ptr().GetPropertiesByName(name)

        cdef _CSProperties* _prop
        cdef CSProperties prop
        props = []
        for n in range(vprop.size()):
            _prop = vprop.at(n)
            prop = CSProperties.fromPtr(_prop)
            props.append(prop)

        return props

    def GetPropertyByType(self, prop_type: int) -> list[CSProperties]:
        """
        Get the properties of a type.

        Parameters
        ----------
        prop_type : int
            The type, e.g. ``PropertyType.METAL`` of
            :mod:`CSXCAD.CSProperties`; types are flags, a property matches
            if it has any of them.

        Returns
        -------
        list of CSProperties
            The properties of that type.
        """
        return self.__GetPropertyByType(prop_type)

    cdef __GetPropertyByType(self, PropertyType prop_type):
        cdef vector[_CSProperties*] vprop
        vprop = self._ptr().GetPropertyByType(prop_type)

        cdef _CSProperties* _prop
        cdef CSProperties prop
        props = []
        for n in range(vprop.size()):
            _prop = vprop.at(n)
            prop = CSProperties.fromPtr(_prop)
            props.append(prop)

        return props

    def SetDrawingTolerance(self, tol: float) -> None:
        """
        Set the drawing tolerance: a coordinate closer to a primitive than
        this counts as inside it, e.g. for `GetPropertyByCoordPriority`. A
        solver usually sets it from its mesh.

        Parameters
        ----------
        tol : float
            The tolerance, in drawing units.
        """
        self._ptr().SetDrawingTolerance(tol)

    def GetDrawingTolerance(self) -> float:
        """
        Get the drawing tolerance, see `SetDrawingTolerance`.

        Returns
        -------
        float
            The tolerance, in drawing units.
        """
        return self._ptr().GetDrawingTolerance()

    def GetPropertyByCoordPriority(self, coord: Vec3, prop_type: int = c_CSProperties.ANY, markFoundAsUsed: bool = False) -> CSProperties | None:
        """
        Find the property at a coordinate: of all primitives there, the
        one with the highest priority.

        Where primitives of different properties and equal priority
        overlap, this takes the property added first; a solver that sorts
        the primitives by priority may take either. Give overlapping
        primitives different priorities.

        Parameters
        ----------
        coord : sequence of 3 floats
            The coordinate, in drawing units.
        prop_type : int
            Look only at properties of this type, e.g.
            ``PropertyType.METAL`` of :mod:`CSXCAD.CSProperties`; all by
            default.
        markFoundAsUsed : bool
            Set the used flag of the primitive found.

        Returns
        -------
        CSProperties or None
            The property, None if no primitive is there.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> csx = ContinuousStructure()
        >>> substrate = csx.AddMaterial('FR4', epsilon=4.3).AddBox([0, 0, 0], [10, 10, 1.5], priority=0)
        >>> via = csx.AddMetal('copper').AddCylinder([5, 5, 0], [5, 5, 1.5], radius=0.3, priority=10)
        >>> csx.GetPropertyByCoordPriority([5, 5, 1]).GetName()
        'copper'
        >>> csx.GetPropertyByCoordPriority([1, 1, 1]).GetName()
        'FR4'
        >>> csx.GetPropertyByCoordPriority([20, 0, 0]) is None
        True
        """
        CheckVec(coord, 'coord')
        cdef double _coord[3]
        for n in range(3):
            _coord[n] = coord[n]
        return self.__GetPropertyByCoordPriority(_coord, prop_type, markFoundAsUsed)

    cdef __GetPropertyByCoordPriority(self, double* coord, PropertyType prop_type, bool markFoundAsUsed):
        cdef _CSPrimitives *prim
        cdef _CSProperties *_prop = self._ptr().GetPropertyByCoordPriority(coord, prop_type, markFoundAsUsed, &prim)
        return CSProperties.fromPtr(_prop)

    def GetAllPrimitives(self, sort: bool = False, prop_type: int = c_CSProperties.ANY) -> list[CSPrimitives]:
        """
        Get all primitives of all properties.

        Parameters
        ----------
        sort : bool
            Sort them by priority, the highest first.
        prop_type : int
            Only those of properties of this type, e.g.
            ``PropertyType.METAL`` of :mod:`CSXCAD.CSProperties`; all by
            default.

        Returns
        -------
        list of CSPrimitives
            The primitives, each of its own class.
        """
        return self.__GetAllPrimitives(sort, prop_type)

    cdef __GetAllPrimitives(self, bool sort, PropertyType prop_type):
        cdef vector[_CSPrimitives*] vprim
        vprim = self._ptr().GetAllPrimitives(sort, prop_type)

        cdef _CSPrimitives* _prim
        cdef CSPrimitives prim
        prims = []
        for n in range(vprim.size()):
            _prim = vprim.at(n)
            prim = CSPrimitives.fromPtr(_prim)
            prims.append(prim)

        return prims

RegisterWrapperFactory(STRUCTURE, ContinuousStructure._from_address)
RegisterWrapperFactory(BACKGROUNDMATERIAL, CSBackgroundMaterial._from_address)
