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
Properties: what the parts of a model are, and what a solver should do
there.

A property is a material (``CSPropMaterial``), a metal, a lumped element,
an excitation, a probe, a field dump, ...; its primitives say where it is.
Properties are made by the structure, e.g. ``csx.AddMaterial('FR4',
epsilon=4.3)``, and the primitives by the property, e.g.
``prop.AddBox(start, stop)``.

Material values are in SI units: conductivity `kappa` in S/m, magnetic
conductivity `sigma` in Ohm/m, `density` in kg/m^3; `epsilon` and `mue` are
relative.

Examples
--------
>>> from CSXCAD import ContinuousStructure
>>> csx = ContinuousStructure()
>>> fr4 = csx.AddMaterial('FR4', epsilon=4.3, kappa=0.001)
>>> box = fr4.AddBox([0, 0, 0], [10, 10, 1.6])
>>> fr4.GetMaterialProperty('epsilon')
4.3
"""

import numpy as np
from CSXCAD.ParameterObjects cimport _ParameterSet, ParameterSet
cimport CSXCAD.CSProperties
cimport CSXCAD.CSPrimitives as c_CSPrimitives
from CSXCAD.CSPrimitives import CSPrimitives
from CSXCAD.CSTransform cimport _CSTransform, CSTransform
from CSXCAD.Utilities import CheckNyDir, CheckVec, _fmt
from CSXCAD.CSObject cimport CSDestructionCallback, wrapper_destroyed
from CSXCAD.CSObject cimport resolve_owner, PROPERTY
from CSXCAD.Utilities import RegisterWrapperFactory
from libc.stdint cimport uintptr_t
import weakref

def hex2color(color: Color) -> Sequence[int]:
    """
    Translate a colour into (R, G, B).

    Parameters
    ----------
    color : str or sequence of int
        ``'#rrggbb'``, ``'#rgb'`` or a colour name such as ``'red'``;
        anything but a str is returned as it is.

    Returns
    -------
    sequence of int
        (R, G, B), each 0 to 255.

    Raises
    ------
    ImportError
        For a colour name without matplotlib, which knows the names.
    """
    if not type(color) is str:
        return color
    digits = color[1:] if color.startswith('#') else ''
    if len(digits) == 3:
        digits = ''.join(d*2 for d in digits)
    if len(digits) == 6:
        try:
            return tuple(int(digits[i:i+2], 16) for i in (0, 2, 4))
        except ValueError:
            pass  # not hex: matplotlib says what is wrong with it
    try:
        import matplotlib.colors
    except ImportError:
        raise ImportError("the colour %r needs matplotlib: install it, or give "
                          "the colour in hex, e.g. '#ff0000'" % color)
    return tuple([int(x*255) for x in matplotlib.colors.to_rgb(color)])


cdef _check_pset(ParameterSet pset):
    if pset is None:
        raise TypeError('a property needs a ParameterSet, not None; '
                        'csx.AddMetal() and the like give it one')


PropertyType.__doc__ = """
Property types, as flags: ``GetType()`` of a property returns the sum of
its flags as an int, e.g. a Lorentz material is ``MATERIAL``,
``DISPERSIVEMATERIAL`` and ``LORENTZMATERIAL``. ``ANY`` matches all.
"""

ABCtype.__doc__ = """
Kind of absorbing boundary, :class:`CSPropAbsorbingBC`:

* ``UNDEFINED`` (0): not set, an error in a solver.
* ``MUR_1ST`` (1): first order Mur.
* ``MUR_1ST_SA`` (2): first order Mur with super absorption.
"""

LEtype.__doc__ = """
Circuit of R, L and C in a :class:`CSPropLumpedElement`:

* ``LE_PARALLEL`` (0): in parallel.
* ``LE_SERIES`` (1): in series.
"""


cdef class CSProperties:
    """
    Base class of all properties; it cannot be created itself.

    Every property has a name, colours for display, attributes, and the
    primitives that place it in space, made with its ``Add...`` methods.
    """
    _instances = weakref.WeakValueDictionary()
    """ Wrapper per live C++ instance, so that looking the same object up twice
    gives the same wrapper. Weak on purpose: a wrapper nobody holds any more must
    be collectable, otherwise it would keep its owner alive forever. """

    @staticmethod
    def fromType(p_type, pset, no_init=False, **kw):
        """
        Internal: create a property of the given type.

        Parameters
        ----------
        p_type : int
            The property type, e.g. ``PropertyType.METAL``.
        pset : ParameterSet
            Parameter set of the new property.
        no_init : bool
            Create only the Python object, without a C++ object.
        **kw
            The keywords of the property's constructor.

        Returns
        -------
        CSProperties or None
            The new property, None for an unknown type.
        """
        if no_init and len(kw)!=0:
            raise ValueError('fromType: a property created with no_init=True takes no other keywords')
        prop = None
        if p_type == CONDUCTINGSHEET + METAL:
            prop = CSPropConductingSheet(pset, no_init=no_init, **kw)
        elif p_type == METAL:
            prop = CSPropMetal(pset, no_init=no_init, **kw)
        elif p_type == MATERIAL:
            prop = CSPropMaterial(pset, no_init=no_init, **kw)
        elif p_type == LUMPED_ELEMENT:
            prop = CSPropLumpedElement(pset, no_init=no_init, **kw)
        elif p_type == EXCITATION:
            prop = CSPropExcitation(pset, no_init=no_init, **kw)
        elif p_type == PROBEBOX:
            prop = CSPropProbeBox(pset, no_init=no_init, **kw)
        elif p_type == DUMPBOX:
            prop = CSPropDumpBox(pset, no_init=no_init, **kw)
        elif p_type == LORENTZMATERIAL + DISPERSIVEMATERIAL + MATERIAL:
            prop = CSPropLorentzMaterial(pset, no_init=no_init, **kw)
        elif p_type == DEBYEMATERIAL + DISPERSIVEMATERIAL + MATERIAL:
            prop = CSPropDebyeMaterial(pset, no_init=no_init, **kw)
        elif p_type == ABSORBING_BC:
            prop = CSPropAbsorbingBC(pset, no_init=no_init, **kw)
        elif p_type == DISCRETE_MATERIAL + MATERIAL:
            prop = CSPropDiscMaterial(pset, no_init=no_init, **kw)

        return prop

    @staticmethod
    def fromTypeName(type_str, pset, no_init=False, **kw):
        """
        Internal: create a property of the given type name.

        Parameters
        ----------
        type_str : str
            The type name, e.g. ``'Metal'`` or ``'Material'``.
        pset : ParameterSet
            Parameter set of the new property.
        no_init : bool
            Create only the Python object, without a C++ object.
        **kw
            The keywords of the property's constructor.

        Returns
        -------
        CSProperties or None
            The new property, None for an unknown name.
        """
        if no_init and len(kw)!=0:
            raise ValueError('fromTypeName: a property created with no_init=True takes no other keywords')
        prop = None
        if type_str=='Material':
            prop = CSPropMaterial(pset, no_init=no_init, **kw)
        elif type_str=='LumpedElement':
            prop = CSPropLumpedElement(pset, no_init=no_init, **kw)
        elif type_str=='Metal':
            prop = CSPropMetal(pset, no_init=no_init, **kw)
        elif type_str=='ConductingSheet':
            prop = CSPropConductingSheet(pset, no_init=no_init, **kw)
        elif type_str=='Excitation':
            prop = CSPropExcitation(pset, no_init=no_init, **kw)
        elif type_str=='ProbeBox':
            prop = CSPropProbeBox(pset, no_init=no_init, **kw)
        elif type_str=='DumpBox':
            prop = CSPropDumpBox(pset, no_init=no_init, **kw)
        elif type_str=='LorentzMaterial':
            prop = CSPropLorentzMaterial(pset, no_init=no_init, **kw)
        elif type_str=='DebyeMaterial':
            prop = CSPropDebyeMaterial(pset, no_init=no_init, **kw)
        elif type_str=='AbsorbingBC':
            prop = CSPropAbsorbingBC(pset, no_init=no_init, **kw)
        elif type_str=='Discrete-Material':
            prop = CSPropDiscMaterial(pset, no_init=no_init, **kw)
        elif type_str=='DiscMaterial':
            prop = CSPropDiscMaterial(pset, no_init=no_init, **kw)

        return prop

    @staticmethod
    cdef fromPtr(_CSProperties  *ptr):
        if ptr == NULL:
            return None
        cdef CSProperties prop
        prop = CSProperties._instances.get(<uintptr_t>ptr, None)
        # an entry whose C++ object is already gone must not be handed out: the
        # weak reference only drops it once the wrapper itself dies
        if prop is not None and prop.thisptr != NULL:
            return prop
        prop = CSProperties.fromType(ptr.GetType(), pset=None, no_init=True)
        if prop is None:
            prop = CSProperties.__new__(CSProperties)
            prop.thisptr = NULL
        prop._SetPtr(ptr)
        return prop

    def __init__(self, ParameterSet pset, *, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Set what all properties have; called by the constructors of the
        property classes, the base class itself cannot be created.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display, see `SetColor`.
        alpha : int
            Opacity for `color`, 0 to 255.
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
        if not self.thisptr:
            raise TypeError('CSProperties is a base class and cannot be created, use a property class such as CSPropMetal')

        self._SetPtr(self.thisptr)

        if color is not None:
            self.SetColor(color, alpha)

        if name is not None:
            self.SetName(name)

    def __dealloc__(self):
        # The C++ property is owned by the ContinuousStructure and can outlive
        # this wrapper, so make sure it does not notify a wrapper that is gone.
        if self.thisptr != NULL:
            self.thisptr.SetDestructionCallback(NULL, NULL)

    @staticmethod
    def _from_address(addr):
        """ Wrapper for the C++ instance at `addr`, \sa CSXCAD.Utilities """
        return CSProperties.fromPtr(<_CSProperties*><uintptr_t>addr)

    cdef _SetPtr(self, _CSProperties *ptr):
        if self.thisptr != NULL and self.thisptr != ptr:
            raise RuntimeError('Different C++ class pointer already assigned to python wrapper class!')
        self.thisptr = ptr
        CSProperties._instances[<uintptr_t>self.thisptr] = self
        self._owner = resolve_owner(self.thisptr)
        self.thisptr.SetDestructionCallback(<CSDestructionCallback>wrapper_destroyed,
                                           <void*>&self.thisptr)

    cdef _CSProperties* _ptr(self) except NULL:
        """ Access the C++ instance, raising if it has already been destroyed.

        The C++ instance is owned by the ContinuousStructure and can be destroyed while this
        wrapper is still referenced from python. \sa wrapper_destroyed
        """
        if self.thisptr == NULL:
            raise RuntimeError('wrapped C++ object of type {} has been deleted'.format(type(self).__name__))
        return self.thisptr

    def __repr__(self):
        if self.thisptr == NULL:
            return f'<{type(self).__name__}, deleted>'
        items = [repr(self.GetName())] + self._repr_items() + [f'primitives={self.GetQtyPrimitives()}']
        return f'{type(self).__name__}({", ".join(items)})'

    def _repr_items(self):
        return []

    def GetCopy(self, incl_prim: bool = False) -> CSProperties:
        """
        Copy this property.

        Parameters
        ----------
        incl_prim : bool
            Copy its primitives too.

        Returns
        -------
        CSProperties
            The copy, of the same class, not added to a structure.
        """
        ptr = self._ptr().GetCopy(incl_prim)
        return CSProperties.fromPtr(ptr)

    copy = GetCopy

    def GetQtyPrimitives(self) -> int:
        """
        Get the number of primitives of this property.

        Returns
        -------
        int
            The number of primitives.
        """
        return self._ptr().GetQtyPrimitives()

    def GetPrimitive(self, index: int) -> CSPrimitives:
        """
        Get one primitive of this property.

        Parameters
        ----------
        index : int
            Index of the primitive; a negative one counts from the end.

        Returns
        -------
        CSPrimitives
            The primitive, of its own class (e.g. CSPrimBox).
        """
        if index<0:
            index = index%self._ptr().GetQtyPrimitives()
        return self.__GetPrimitive(index)

    def GetAllPrimitives(self) -> list[CSPrimitives]:
        """
        Get all primitives of this property.

        Returns
        -------
        list of CSPrimitives
            The primitives, each of its own class.
        """
        return [self.GetPrimitive(n) for n in range(self.GetQtyPrimitives())]

    cdef __GetPrimitive(self, size_t index):
        return CSPrimitives.fromPtr(self._ptr().GetPrimitive(index))

    def GetType(self) -> int:
        """
        Get the type of this property.

        Returns
        -------
        int
            The type, a sum of :class:`PropertyType` flags (an IntEnum of
            this module), e.g. ``PropertyType.METAL``, or
            ``CONDUCTINGSHEET + METAL`` for a conducting sheet.
        """
        return self._ptr().GetType()

    def GetTypeString(self) -> str:
        """
        Get the type of this property as a name.

        Returns
        -------
        str
            The name, e.g. ``'Metal'``; it is also the XML element name.
        """
        return self._ptr().GetTypeString().decode('UTF-8')

    def GetParameterSet(self) -> ParameterSet:
        """
        Get the parameter set of this property.

        Returns
        -------
        ParameterSet
            The parameter set.
        """
        return ParameterSet.fromPtr(self._ptr().GetParameterSet())

    def GetMaterial(self) -> bool:
        """
        Check if this property is a material (it has epsilon, mue, kappa,
        sigma).

        Returns
        -------
        bool
            True for materials.
        """
        return self._ptr().GetMaterial()

    def GetID(self) -> int:
        """
        Get the ID of this property, unique within its structure.

        Returns
        -------
        int
            The ID.
        """
        return self._ptr().GetID()

    def SetName(self, name: str) -> None:
        """
        Set the name of this property.

        Parameters
        ----------
        name : str
            The name; names need not be unique.
        """
        self._ptr().SetName(name.encode('UTF-8'))

    def GetName(self) -> str:
        """
        Get the name of this property.

        Returns
        -------
        str
            The name.
        """
        return self._ptr().GetName().decode('UTF-8')

    def SetColor(self, color: Color, alpha: int = 255) -> None:
        """
        Set the fill and the edge colour, for display.

        Parameters
        ----------
        color : str or sequence of int
            ``'#rrggbb'``, ``'#rgb'``, (R, G, B) with 0 to 255 each, or a
            colour name such as ``'red'``, which needs matplotlib.
        alpha : int
            Opacity, 0 (transparent) to 255.
        """
        self.SetFillColor(color, alpha)
        self.SetEdgeColor(color, alpha)

    def SetFillColor(self, color: Color, alpha: int = 255) -> None:
        """
        Set the fill colour, for display.

        Parameters
        ----------
        color : str or sequence of int
            See `SetColor`.
        alpha : int
            Opacity, 0 (transparent) to 255.
        """
        rgb = hex2color(color)
        self._ptr().SetFillColor(rgb[0], rgb[1], rgb[2], alpha)

    def GetFillColor(self) -> tuple[int, int, int, int]:
        """
        Get the fill colour.

        Returns
        -------
        tuple of int
            (R, G, B, alpha), each 0 to 255.
        """
        cdef RGBa rgba
        rgba = self._ptr().GetFillColor()
        return (rgba.R, rgba.G, rgba.B, rgba.a)

    def SetEdgeColor(self, color: Color, alpha: int = 255) -> None:
        """
        Set the edge colour, for display.

        Parameters
        ----------
        color : str or sequence of int
            See `SetColor`.
        alpha : int
            Opacity, 0 (transparent) to 255.
        """
        rgb = hex2color(color)
        self._ptr().SetEdgeColor(rgb[0], rgb[1], rgb[2], alpha)

    def GetEdgeColor(self) -> tuple[int, int, int, int]:
        """
        Get the edge colour.

        Returns
        -------
        tuple of int
            (R, G, B, alpha), each 0 to 255.
        """
        cdef RGBa rgba
        rgba = self._ptr().GetEdgeColor()
        return (rgba.R, rgba.G, rgba.B, rgba.a)

    def GetVisibility(self) -> bool:
        """
        Get whether the property is shown, for display.

        Returns
        -------
        bool
            True if shown.
        """
        return self._ptr().GetVisibility()

    def SetVisibility(self, val: bool) -> None:
        """
        Set whether the property is shown, for display.

        Parameters
        ----------
        val : bool
            True to show it.
        """
        self._ptr().SetVisibility(val)

    def SetRenderMode(self, mode: str | None) -> None:
        """
        Set how a viewer draws the property. The mode is kept in the
        attribute ``RenderMode``, so it is saved with the XML file.

        Parameters
        ----------
        mode : str or None
            ``'solid'``, ``'edges'`` or ``'solid+edges'``; None removes the
            setting, so that the viewer's default applies.

        Raises
        ------
        ValueError
            If `mode` is none of these.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> fr4 = ContinuousStructure().AddMaterial('FR4', epsilon=4.3)
        >>> fr4.SetRenderMode('edges')
        >>> fr4.GetRenderMode()
        'edges'
        """
        if mode is None:
            if self.ExistAttribute('RenderMode'):
                self.RemoveAttribute('RenderMode')
            return
        if mode not in ('solid', 'edges', 'solid+edges'):
            raise ValueError(f"SetRenderMode: unknown mode {mode!r}, use 'solid', 'edges', 'solid+edges' or None")
        self.SetAttributeValue('RenderMode', mode)

    def GetRenderMode(self) -> str | None:
        """
        Get how a viewer draws the property, see `SetRenderMode`.

        Returns
        -------
        str or None
            ``'solid'``, ``'edges'`` or ``'solid+edges'``, None if not set.
        """
        if not self.ExistAttribute('RenderMode'):
            return None
        return self.GetAttributeValue('RenderMode')

    def SetCoordInputType(self, int ctype) -> None:
        """
        Set the coordinate system of the weighting functions.

        Parameters
        ----------
        ctype : {0, 1}
            0 for Cartesian, 1 for cylindrical coordinates.
        """
        self._ptr().SetCoordInputType(<CoordinateSystem>ctype)

    def GetCoordInputType(self) -> CoordinateSystem:
        """
        Get the coordinate system of the weighting functions.

        Returns
        -------
        CoordinateSystem
            ``CARTESIAN`` (0) or ``CYLINDRICAL`` (1).
        """
        return <CoordinateSystem>self._ptr().GetCoordInputType()

    def ExistAttribute(self, name: str) -> bool:
        """
        Check if an attribute exists.

        Attributes are free name/value pairs, stored in the XML.

        Parameters
        ----------
        name : str
            The attribute name.

        Returns
        -------
        bool
            True if it exists.
        """
        return self._ptr().ExistAttribute(name.encode('UTF-8'))

    def GetAttributeValue(self, name: str) -> str:
        """
        Get the value of an attribute.

        Parameters
        ----------
        name : str
            The attribute name.

        Returns
        -------
        str
            The value, empty if there is no such attribute.
        """
        return self._ptr().GetAttributeValue(name.encode('UTF-8')).decode('UTF-8')

    def SetAttributeValue(self, name: str, val: str) -> None:
        """
        Set an attribute, adding it if it does not exist.

        Parameters
        ----------
        name : str
            The attribute name.
        val : str
            The value.
        """
        self._ptr().SetAttributeValue(name.encode('UTF-8'), val.encode('UTF-8'))

    AddAttribute = SetAttributeValue

    def RemoveAttribute(self, name: str) -> None:
        """
        Remove an attribute.

        Parameters
        ----------
        name : str
            The attribute name.
        """
        self._ptr().RemoveAttribute(name.encode('UTF-8'))

    def GetAttributeNames(self) -> tuple[str, ...]:
        """
        Get the names of all attributes.

        Returns
        -------
        tuple of str
            The names.
        """
        attr_names = self._ptr().GetAttributeNames()
        return tuple([name.decode('UTF-8') for name in attr_names])

    def GetAttributes(self) -> dict[str, str]:
        """
        Get all attributes.

        Returns
        -------
        dict
            Name to value.
        """
        attr = dict()
        for name in self.GetAttributeNames():
            attr[name] = self.GetAttributeValue(name)
        return attr

    def AddPoint(self, coord: Vec3, *, priority: int = 0) -> CSPrimPoint:
        """
        Add a point.

        Parameters
        ----------
        coord : sequence of 3 floats
            The coordinate, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimPoint
            The new point.
        """
        return self.__CreatePrimitive(c_CSPrimitives.POINT, coord=coord, priority=priority)

    def AddBox(self, start: Vec3, stop: Vec3, *, priority: int = 0) -> CSPrimBox:
        """
        Add a box between two corners.

        A box with zero size in one direction is a sheet; in cylindrical
        coordinates the corners are (r, a, z), see :class:`CSPrimBox`.

        Parameters
        ----------
        start, stop : sequence of 3 floats
            Two opposite corners, in drawing units, in any order.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimBox
            The new box.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> metal = ContinuousStructure().AddMetal('metal')
        >>> box = metal.AddBox([0, 0, 0], [10, 5, 1], priority=10)
        >>> box.GetPriority()
        10
        """
        return self.__CreatePrimitive(c_CSPrimitives.BOX, start=start, stop=stop, priority=priority)

    def AddCylinder(self, start: Vec3, stop: Vec3, radius: float, *, priority: int = 0) -> CSPrimCylinder:
        """
        Add a cylinder around the axis from `start` to `stop`.

        Parameters
        ----------
        start, stop : sequence of 3 floats
            The ends of the axis, in drawing units.
        radius : float
            The radius, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimCylinder
            The new cylinder.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> wire = ContinuousStructure().AddMetal('wire')
        >>> cyl = wire.AddCylinder([0, 0, 0], [0, 0, 10], radius=0.5)
        >>> cyl.GetRadius()
        0.5
        """
        return self.__CreatePrimitive(c_CSPrimitives.CYLINDER, start=start, stop=stop, radius=radius, priority=priority)

    def AddCylindricalShell(self, start: Vec3, stop: Vec3, radius: float, shell_width: float, *, priority: int = 0) -> CSPrimCylindricalShell:
        """
        Add a hollow cylinder around the axis from `start` to `stop`.

        Parameters
        ----------
        start, stop : sequence of 3 floats
            The ends of the axis, in drawing units.
        radius : float
            The radius of the middle of the shell, in drawing units.
        shell_width : float
            The thickness of the shell, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimCylindricalShell
            The new shell.
        """
        return self.__CreatePrimitive(c_CSPrimitives.CYLINDRICALSHELL, start=start, stop=stop, radius=radius, shell_width=shell_width, priority=priority)

    def AddSphere(self, center: Vec3, radius: float, *, priority: int = 0) -> CSPrimSphere:
        """
        Add a sphere.

        Parameters
        ----------
        center : sequence of 3 floats
            The center, in drawing units.
        radius : float
            The radius, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimSphere
            The new sphere.
        """
        return self.__CreatePrimitive(c_CSPrimitives.SPHERE, center=center, radius=radius, priority=priority)

    def AddSphericalShell(self, center: Vec3, radius: float, shell_width: float, *, priority: int = 0) -> CSPrimSphericalShell:
        """
        Add a hollow sphere.

        Parameters
        ----------
        center : sequence of 3 floats
            The center, in drawing units.
        radius : float
            The radius of the middle of the shell, in drawing units.
        shell_width : float
            The thickness of the shell, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimSphericalShell
            The new shell.
        """
        return self.__CreatePrimitive(c_CSPrimitives.SPHERICALSHELL, center=center, radius=radius, shell_width=shell_width, priority=priority)

    def AddPolygon(self, points: Points2, norm_dir: Direction, elevation: float, *, priority: int = 0) -> CSPrimPolygon:
        """
        Add a flat polygon in a plane normal to x, y or z.

        Parameters
        ----------
        points : array_like, shape (2, N)
            The corners as two sequences, shape (2, N): the two coordinates
            in the plane, in cyclic order after `norm_dir`, i.e. (y, z) for
            x, (z, x) for y, (x, y) for z; in drawing units.
        norm_dir : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The normal of the plane.
        elevation : float
            Position of the plane along the normal, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimPolygon
            The new polygon.

        Examples
        --------
        A triangle in the plane z = 1:

        >>> from CSXCAD import ContinuousStructure
        >>> metal = ContinuousStructure().AddMetal('metal')
        >>> tri = metal.AddPolygon([[0, 10, 0], [0, 0, 5]], norm_dir='z', elevation=1)
        >>> tri.GetQtyCoords()
        3
        """
        return self.__CreatePrimitive(c_CSPrimitives.POLYGON, points=points, norm_dir=norm_dir, elevation=elevation, priority=priority)

    def AddLinPoly(self, points: Points2, norm_dir: Direction, elevation: float, length: float, *, priority: int = 0) -> CSPrimLinPoly:
        """
        Add a polygon extruded along its normal, from `elevation` to
        `elevation` + `length`.

        Parameters
        ----------
        points : array_like, shape (2, N)
            The corners as two sequences, shape (2, N), see `AddPolygon`.
        norm_dir : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The normal of the plane, the direction of the extrusion.
        elevation : float
            Position of the base along the normal, in drawing units.
        length : float
            Length of the extrusion, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimLinPoly
            The new extruded polygon.
        """
        return self.__CreatePrimitive(c_CSPrimitives.LINPOLY, points=points, norm_dir=norm_dir, elevation=elevation, length=length, priority=priority)

    def AddRotPoly(self, points: Points2, norm_dir: Direction, elevation: float, rot_axis: Direction, angle: Sequence[float], *, priority: int = 0) -> CSPrimRotPoly:
        """
        Add a polygon rotated around an axis in its plane, through the origin.

        Parameters
        ----------
        points : array_like, shape (2, N)
            The corners as two sequences, shape (2, N), see `AddPolygon`.
        norm_dir : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The normal of the plane of the polygon.
        elevation : float
            Position of the plane along the normal, in drawing units.
        rot_axis : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The rotation axis, in the plane of the polygon.
        angle : sequence of 2 floats
            Start and stop angle of the rotation, in radians; (0, 2 pi) is a
            full turn.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimRotPoly
            The new rotated polygon.
        """
        return self.__CreatePrimitive(c_CSPrimitives.ROTPOLY, points=points, norm_dir=norm_dir, elevation=elevation, rot_axis=rot_axis, angle=angle, priority=priority)

    def AddCurve(self, points: Points3, *, priority: int = 0) -> CSPrimCurve:
        """
        Add a polyline through 3D points, without thickness.

        Parameters
        ----------
        points : array_like, shape (3, N)
            The points as three sequences x, y, z, shape (3, N), in drawing
            units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimCurve
            The new curve.
        """
        return self.__CreatePrimitive(c_CSPrimitives.CURVE, points=points, priority=priority)

    def AddWire(self, points: Points3, radius: float, *, priority: int = 0) -> CSPrimWire:
        """
        Add a wire: a polyline through 3D points, with a radius.

        Parameters
        ----------
        points : array_like, shape (3, N)
            The points as three sequences x, y, z, shape (3, N), in drawing
            units.
        radius : float
            The radius, in drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimWire
            The new wire.
        """
        return self.__CreatePrimitive(c_CSPrimitives.WIRE, points=points, radius=radius, priority=priority)

    def AddPolyhedron(self, *, priority: int = 0) -> CSPrimPolyhedron:
        """
        Add an empty polyhedron; add its vertices and faces with
        :meth:`CSPrimPolyhedron.AddVertex` and
        :meth:`CSPrimPolyhedron.AddFace`.

        Parameters
        ----------
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimPolyhedron
            The new polyhedron.
        """
        return self.__CreatePrimitive(c_CSPrimitives.POLYHEDRON, priority=priority)

    def AddPolyhedronReader(self, filename: str, *, priority: int = 0) -> CSPrimPolyhedronReader:
        """
        Add a polyhedron read from an STL or PLY file.

        Parameters
        ----------
        filename : str
            The file, ``.stl`` or ``.ply``; its coordinates are taken as
            drawing units.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimPolyhedronReader
            The new polyhedron; the file is read when the structure is
            used, or with :meth:`CSPrimPolyhedronReader.ReadFile`.
        """
        return self.__CreatePrimitive(c_CSPrimitives.POLYHEDRONREADER, filename=filename, priority=priority)

    def AddMultiBox(self, boxes: Sequence[tuple[Vec3, Vec3]] | None = None, *, priority: int = 0) -> CSPrimMultiBox:
        """
        Add a set of boxes as one primitive.

        Parameters
        ----------
        boxes : sequence of (start, stop), optional
            The boxes, each as two opposite corners, in drawing units; more
            can be added with :meth:`CSPrimMultiBox.AddBox`.
        priority : int
            Where primitives overlap, the higher priority wins.

        Returns
        -------
        CSPrimMultiBox
            The new multi-box.
        """
        return self.__CreatePrimitive(c_CSPrimitives.MULTIBOX, boxes=boxes, priority=priority)

    def __CreatePrimitive(self, prim_type, **kw):
        pset = self.GetParameterSet()
        return CSPrimitives.fromType(prim_type, pset, self, **kw)

###############################################################################
cdef class CSPropMaterial(CSProperties):
    """
    A material: relative permittivity `epsilon`, relative permeability
    `mue`, electric conductivity `kappa` (S/m), magnetic conductivity
    `sigma` (Ohm/m) and `density` (kg/m^3).

    Each of epsilon, mue, kappa, sigma is a float, or three values, one
    per direction. The material is isotropic unless ``SetIsotropy(False)``
    is called: until then only the first of three values counts, for all
    directions. Unset, the values are 1, 1, 0, 0; the density is 0.
    Weighting functions (`SetMaterialWeight`) make a value depend on the
    position.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> mat = ContinuousStructure().AddMaterial('sub', epsilon=[2, 2, 4])
    >>> mat.SetIsotropy(False)      # without it, only the 2 counts
    >>> mat.GetMaterialProperty('epsilon').tolist()
    [2.0, 2.0, 4.0]
    """
    def __init__(self, ParameterSet pset, *, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a material; ``csx.AddMaterial(name, ...)`` does the same and
        adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        epsilon, mue : float or sequence of 3 floats, optional
            Relative permittivity and permeability.
        kappa : float or sequence of 3 floats, optional
            Electric conductivity, in S/m.
        sigma : float or sequence of 3 floats, optional
            Magnetic conductivity, in Ohm/m.
        density : float, optional
            Density, in kg/m^3.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropMaterial, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropMaterial(pset.thisptr)

        self.SetMaterialProperty(epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density)

        super(CSPropMaterial, self).__init__(pset, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = []
        for k, default in (('epsilon', 1), ('mue', 1), ('kappa', 0), ('sigma', 0)):
            v = self.GetMaterialProperty(k)
            if np.any(np.asarray(v) != default):
                items.append(f'{k}={_fmt(v)}')
        if not self.GetIsotropy():
            items.append('isotropic=False')
        density = self.GetMaterialProperty('density')
        if density != 0:
            items.append(f'density={_fmt(density)}')
        return items

    def SetIsotropy(self, val: bool) -> None:
        """
        Set whether the material is isotropic.

        Parameters
        ----------
        val : bool
            True: the value of the first direction holds for all three.
        """
        (<_CSPropMaterial*>self._ptr()).SetIsotropy(val)

    def GetIsotropy(self) -> bool:
        """
        Get whether the material is isotropic.

        Returns
        -------
        bool
            True if the value of the first direction holds for all three.
        """
        return (<_CSPropMaterial*>self._ptr()).GetIsotropy()

    def SetMaterialProperty(self, *, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None) -> None:
        """
        Set material values; those not given stay as they are.

        Three values per direction count only for an anisotropic material,
        see `SetIsotropy`.

        Parameters
        ----------
        epsilon, mue : float or sequence of 3 floats, optional
            Relative permittivity and permeability.
        kappa : float or sequence of 3 floats, optional
            Electric conductivity, in S/m.
        sigma : float or sequence of 3 floats, optional
            Magnetic conductivity, in Ohm/m.
        density : float, optional
            Density, in kg/m^3.

        Raises
        ------
        ValueError
            If a value is neither a number nor three numbers.
        """
        values = (('epsilon', epsilon), ('mue', mue), ('kappa', kappa), ('sigma', sigma))
        for prop_name, val in values:
            if val is None:
                continue
            if np.ndim(val)==0:
                self._SetMaterialPropertyDir(prop_name, 0, val)
                continue
            CheckVec(val, prop_name)
            for n in range(3):
                self._SetMaterialPropertyDir(prop_name, n, val[n])
        if density is not None:
            (<_CSPropMaterial*>self._ptr()).SetDensity(density)

    def _SetMaterialPropertyDir(self, prop_name, ny, val):
        if prop_name=='epsilon':
            return (<_CSPropMaterial*>self._ptr()).SetEpsilon(val, ny)
        elif prop_name=='mue':
            return (<_CSPropMaterial*>self._ptr()).SetMue(val, ny)
        elif prop_name=='kappa':
            return (<_CSPropMaterial*>self._ptr()).SetKappa(val, ny)
        elif prop_name=='sigma':
            return (<_CSPropMaterial*>self._ptr()).SetSigma(val, ny)
        else:
            raise ValueError(f"unknown material property {prop_name!r}, use 'epsilon', 'mue', 'kappa', 'sigma' or 'density'")

    def SetMaterialWeight(self, *, epsilon: str | Sequence[str] | None = None, mue: str | Sequence[str] | None = None, kappa: str | Sequence[str] | None = None, sigma: str | Sequence[str] | None = None, density: str | None = None) -> None:
        """
        Set weighting functions: each material value is multiplied with its
        function of the position.

        A function is an expression in the variables ``x``, ``y``, ``z``,
        ``rho`` (distance to the z-axis), ``r`` (distance to the origin),
        ``a`` (azimuth angle) and ``t`` (polar angle), e.g.
        ``'1 + 0.1*x'``. The coordinates are in drawing units, not
        scaled to metres.

        Parameters
        ----------
        epsilon, mue, kappa, sigma : str or sequence of 3 str, optional
            One function, or one per direction.
        density : str, optional
            The function for the density.

        Raises
        ------
        ValueError
            If a value is neither a str nor three of them.

        Examples
        --------
        >>> from CSXCAD import ContinuousStructure
        >>> mat = ContinuousStructure().AddMaterial('graded', epsilon=2)
        >>> mat.SetMaterialWeight(epsilon='1 + z/10')
        >>> mat.GetMaterialWeight('epsilon')
        '1 + z/10'
        """
        values = (('epsilon', epsilon), ('mue', mue), ('kappa', kappa), ('sigma', sigma))
        for prop_name, val in values:
            if val is None:
                continue
            if isinstance(val, str):
                self._SetMaterialWeightDir(prop_name, 0, val)
                continue
            CheckVec(val, prop_name)
            for n in range(3):
                self._SetMaterialWeightDir(prop_name, n, val[n])
        if density is not None:
            (<_CSPropMaterial*>self._ptr()).SetDensityWeightFunction(density.encode('UTF-8'))

    def _SetMaterialWeightDir(self, prop_name, ny, val):
        val = val.encode('UTF-8')
        if prop_name=='epsilon':
            return (<_CSPropMaterial*>self._ptr()).SetEpsilonWeightFunction(val, ny)
        elif prop_name=='mue':
            return (<_CSPropMaterial*>self._ptr()).SetMueWeightFunction(val, ny)
        elif prop_name=='kappa':
            return (<_CSPropMaterial*>self._ptr()).SetKappaWeightFunction(val, ny)
        elif prop_name=='sigma':
            return (<_CSPropMaterial*>self._ptr()).SetSigmaWeightFunction(val, ny)
        else:
            raise ValueError(f"unknown material property {prop_name!r}, use 'epsilon', 'mue', 'kappa', 'sigma' or 'density'")

    def GetMaterialProperty(self, prop_name: str) -> float | npt.NDArray[np.float64]:
        """
        Get a material value.

        Parameters
        ----------
        prop_name : str
            ``'epsilon'``, ``'mue'``, ``'kappa'``, ``'sigma'`` or
            ``'density'``.

        Returns
        -------
        float or numpy.ndarray
            A float for an isotropic material and for the density, else
            the three values, shape (3,). ``np.atleast_1d`` makes both an
            array.

        Raises
        ------
        ValueError
            For an unknown `prop_name`.
        """
        if prop_name == 'density':
            return (<_CSPropMaterial*>self._ptr()).GetDensity()
        if (<_CSPropMaterial*>self._ptr()).GetIsotropy():
            return self._GetMaterialPropertyDir(prop_name, 0)
        val = np.zeros(3)
        for n in range(3):
            val[n] = self._GetMaterialPropertyDir(prop_name, n)
        return val

    def _GetMaterialPropertyDir(self, prop_name, ny):
        if prop_name=='epsilon':
            return (<_CSPropMaterial*>self._ptr()).GetEpsilon(ny)
        elif prop_name=='mue':
            return (<_CSPropMaterial*>self._ptr()).GetMue(ny)
        elif prop_name=='kappa':
            return (<_CSPropMaterial*>self._ptr()).GetKappa(ny)
        elif prop_name=='sigma':
            return (<_CSPropMaterial*>self._ptr()).GetSigma(ny)
        else:
            raise ValueError(f"unknown material property {prop_name!r}, use 'epsilon', 'mue', 'kappa', 'sigma' or 'density'")

    def GetMaterialWeight(self, prop_name: str) -> str | list[str]:
        """
        Get a weighting function.

        Parameters
        ----------
        prop_name : str
            ``'epsilon'``, ``'mue'``, ``'kappa'``, ``'sigma'`` or
            ``'density'``.

        Returns
        -------
        str or list of str
            One function for an isotropic material and for the density,
            else three.

        Raises
        ------
        ValueError
            For an unknown `prop_name`.
        """
        if prop_name == 'density':
            return (<_CSPropMaterial*>self._ptr()).GetDensityWeightFunction().decode('UTF-8')
        if (<_CSPropMaterial*>self._ptr()).GetIsotropy():
            return self._GetMaterialWeightDir(prop_name, 0).decode('UTF-8')
        val = ['', '', '']
        for n in range(3):
            val[n] = self._GetMaterialWeightDir(prop_name, n).decode('UTF-8')
        return val

    def _GetMaterialWeightDir(self, prop_name, ny):
        if prop_name=='epsilon':
            return (<_CSPropMaterial*>self._ptr()).GetEpsilonWeightFunction(ny)
        elif prop_name=='mue':
            return (<_CSPropMaterial*>self._ptr()).GetMueWeightFunction(ny)
        elif prop_name=='kappa':
            return (<_CSPropMaterial*>self._ptr()).GetKappaWeightFunction(ny)
        elif prop_name=='sigma':
            return (<_CSPropMaterial*>self._ptr()).GetSigmaWeightFunction(ny)
        else:
            raise ValueError(f"unknown material property {prop_name!r}, use 'epsilon', 'mue', 'kappa', 'sigma' or 'density'")

###############################################################################
cdef class CSPropAbsorbingBC(CSProperties):
    """
    A local absorbing boundary on a sheet, e.g. to terminate a port.

    Supported is a first order Mur boundary, also with "super absorption",
    which absorbs about 10 dB more. Its primitives should be sheets; the
    normal is taken from the sheet, `NormalSignPositive` gives its sign.
    """
    def __init__(self, ParameterSet pset, *, NormalSignPositive: bool | None = None, PhaseVelocity: float | None = None, AbsorbingBoundaryType: Literal[0, 1, 2] | ABCtype | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create an absorbing boundary; ``csx.AddAbsorbingBC(name, ...)`` does
        the same and adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        NormalSignPositive : bool, optional
            The wave leaves through the sheet in the positive (True) or the
            negative direction of its normal.
        PhaseVelocity : float, optional
            Phase velocity of the wave to absorb, in m/s; the speed of
            light in vacuum by default.
        AbsorbingBoundaryType : {0, 1, 2} or ABCtype, optional
            1 for Mur first order (``MUR_1ST``), 2 for Mur first order with
            super absorption (``MUR_1ST_SA``); 0 (``UNDEFINED``) is an error
            in a solver.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            self.thisptr = NULL
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropAbsorbingBC(pset.thisptr)

        if NormalSignPositive is not None:
            self.SetNormalSignPositive(NormalSignPositive)
        if PhaseVelocity is not None:
            self.SetPhaseVelocity(PhaseVelocity)
        if AbsorbingBoundaryType is not None:
            self.SetAbsorbingBoundaryType(AbsorbingBoundaryType)

        super(CSPropAbsorbingBC, self).__init__(pset, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = [f'AbsorbingBoundaryType={self.GetAbsorbingBoundaryType()}', f'PhaseVelocity={_fmt(self.GetPhaseVelocity())}']
        if not self.GetNormalSignPositive():
            items.append('NormalSignPositive=False')
        return items

    def SetNormalSignPositive(self, val: bool) -> None:
        """
        Set the sign of the normal.

        Parameters
        ----------
        val : bool
            The wave leaves in the positive (True) or the negative direction
            of the sheet's normal.
        """
        (<_CSPropAbsorbingBC*>self._ptr()).SetNormalSignPositive(val)

    def GetNormalSignPositive(self) -> bool:
        """
        Get the sign of the normal.

        Returns
        -------
        bool
            True for the positive direction.
        """
        return (<_CSPropAbsorbingBC*>self._ptr()).GetNormalSignPositive()

    def SetPhaseVelocity(self, val: float) -> None:
        """
        Set the phase velocity of the wave to absorb.

        Parameters
        ----------
        val : float
            The phase velocity, in m/s.
        """
        (<_CSPropAbsorbingBC*>self._ptr()).SetPhaseVelocity(val)

    def GetPhaseVelocity(self) -> float:
        """
        Get the phase velocity of the wave to absorb.

        Returns
        -------
        float
            The phase velocity, in m/s; the speed of light in vacuum if
            not set.
        """
        return (<_CSPropAbsorbingBC*>self._ptr()).GetPhaseVelocity()

    def SetAbsorbingBoundaryType(self, val: Literal[0, 1, 2] | ABCtype) -> None:
        """
        Set the kind of boundary.

        Parameters
        ----------
        val : {0, 1, 2} or ABCtype
            1 for Mur first order, 2 for Mur first order with super
            absorption, 0 for undefined.
        """
        (<_CSPropAbsorbingBC*>self._ptr()).SetAbsorbingBoundaryType(val)

    def GetAbsorbingBoundaryType(self) -> ABCtype:
        """
        Get the kind of boundary.

        Returns
        -------
        ABCtype
            ``MUR_1ST`` (1) for Mur first order, ``MUR_1ST_SA`` (2) for Mur
            first order with super absorption, ``UNDEFINED`` (0).
        """
        return (<_CSPropAbsorbingBC*>self._ptr()).GetAbsorbingBoundaryType()

###############################################################################
cdef class CSPropLumpedElement(CSProperties):
    """
    A lumped element: a resistance `R`, capacitance `C` and inductance `L`
    along a direction `ny`, in parallel or in series.

    With `caps`, a thin metal plate at each end makes sure the element
    touches the lines it connects. Its primitive is usually a box spanning
    the gap along `ny`.

    Examples
    --------
    A 10 nH inductor along x:

    >>> from CSXCAD import ContinuousStructure
    >>> ind = ContinuousStructure().AddLumpedElement('L1', ny='x', caps=True, L=10e-9, LEtype=1)
    >>> box = ind.AddBox([0, 0, 0], [1, 1, 0])
    >>> ind.GetInductance()
    1e-08
    """
    def __init__(self, ParameterSet pset, *, R: float | None = None, L: float | None = None, C: float | None = None, ny: Direction | None = None, caps: bool | None = None, LEtype: Literal[0, 1] | LEtype | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a lumped element; ``csx.AddLumpedElement(name, ...)`` does the
        same and adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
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
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropLumpedElement, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropLumpedElement(pset.thisptr)

        if R is not None:
            self.SetResistance(R)
        if L is not None:
            self.SetInductance(L)
        if C is not None:
            self.SetCapacity(C)
        if ny is not None:
            self.SetDirection(ny)
        if caps is not None:
            self.SetCaps(caps)
        # without a type, the element is parallel
        self.SetLEtype(LE_PARALLEL if LEtype is None else LEtype)

        super(CSPropLumpedElement, self).__init__(pset, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = []
        for k, v in (('R', self.GetResistance()), ('L', self.GetInductance()), ('C', self.GetCapacity())):
            if not np.isnan(v):
                items.append(f'{k}={_fmt(v)}')
        if self.GetDirection() >= 0:
            items.append(f"ny={'xyz'[self.GetDirection()]!r}")
        items.append(f'caps={self.GetCaps()}')
        if self.GetLEtype() != 0:
            items.append(f'LEtype={self.GetLEtype()}')
        return items

    def SetResistance(self, val: float) -> None:
        """
        Set the resistance.

        Parameters
        ----------
        val : float
            The resistance, in Ohm.
        """
        (<_CSPropLumpedElement*>self._ptr()).SetResistance(val)

    def GetResistance(self) -> float:
        """
        Get the resistance.

        Returns
        -------
        float
            The resistance, in Ohm.
        """
        return (<_CSPropLumpedElement*>self._ptr()).GetResistance()

    def SetCapacity(self, val: float) -> None:
        """
        Set the capacitance.

        Parameters
        ----------
        val : float
            The capacitance, in F.
        """
        (<_CSPropLumpedElement*>self._ptr()).SetCapacity(val)

    def GetCapacity(self) -> float:
        """
        Get the capacitance.

        Returns
        -------
        float
            The capacitance, in F.
        """
        return (<_CSPropLumpedElement*>self._ptr()).GetCapacity()

    def SetInductance(self, val: float) -> None:
        """
        Set the inductance.

        Parameters
        ----------
        val : float
            The inductance, in H.
        """
        (<_CSPropLumpedElement*>self._ptr()).SetInductance(val)

    def GetInductance(self) -> float:
        """
        Get the inductance.

        Returns
        -------
        float
            The inductance, in H.
        """
        return (<_CSPropLumpedElement*>self._ptr()).GetInductance()

    def SetDirection(self, ny: Direction) -> None:
        """
        Set the direction of the element.

        Parameters
        ----------
        ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
            The direction.
        """
        (<_CSPropLumpedElement*>self._ptr()).SetDirection(CheckNyDir(ny))

    def GetDirection(self) -> int:
        """
        Get the direction of the element.

        Returns
        -------
        int
            0, 1 or 2.
        """
        return (<_CSPropLumpedElement*>self._ptr()).GetDirection()

    def SetCaps(self, val: bool) -> None:
        """
        Set whether a metal plate is added at each end.

        Parameters
        ----------
        val : bool
            True to add them.
        """
        (<_CSPropLumpedElement*>self._ptr()).SetCaps(val)

    def GetCaps(self) -> bool:
        """
        Get whether a metal plate is added at each end.

        Returns
        -------
        bool
            True if they are.
        """
        return (<_CSPropLumpedElement*>self._ptr()).GetCaps()==1

    def SetLEtype(self, val: Literal[0, 1] | LEtype) -> None:
        """
        Set the circuit of R, L and C.

        Parameters
        ----------
        val : {0, 1} or LEtype
            0 for parallel, 1 for series.
        """
        (<_CSPropLumpedElement*>self._ptr()).SetLEtype(val)

    def GetLEtype(self) -> LEtype:
        """
        Get the circuit of R, L and C.

        Returns
        -------
        LEtype
            ``LE_PARALLEL`` (0) or ``LE_SERIES`` (1).
        """
        return (<_CSPropLumpedElement*>self._ptr()).GetLEtype()

###############################################################################
cdef class CSPropMetal(CSProperties):
    """
    A perfect electric conductor (PEC).

    For a conductor with finite conductivity see
    :class:`CSPropConductingSheet` or a :class:`CSPropMaterial` with
    `kappa`.
    """
    def __init__(self, ParameterSet pset, *, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a metal; ``csx.AddMetal(name)`` does the same and adds it to
        the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropMetal, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropMetal(pset.thisptr)
        super(CSPropMetal, self).__init__(pset, name=name, color=color, alpha=alpha)

###############################################################################
cdef class CSPropConductingSheet(CSPropMetal):
    """
    A conductor with finite conductivity, e.g. copper.

    Its primitives give its shape; a 2D primitive (a sheet) has no thickness
    of its own and takes `thickness`. An optional surface roughness
    describes the rms height of the surface profile. How a solver models the
    conductor and its roughness is up to the solver.

    For a perfect conductor see :class:`CSPropMetal`. A
    :class:`CSPropMaterial` with `kappa` describes a conductor with finite
    conductivity too, as a lossy medium.
    """
    def __init__(self, ParameterSet pset, *, conductivity: float | None = None, thickness: float | None = None, roughness: float | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a conductor with finite conductivity;
        ``csx.AddConductingSheet(name, ...)`` does the same and adds it to the
        structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        conductivity : float, optional
            Conductivity, in S/m, e.g. 56e6 for copper.
        thickness : float, optional
            Thickness for 2D primitives, which have none of their own, in m,
            e.g. 18e-6.
        roughness : float, optional
            Surface roughness, the rms height of the surface profile (Rq),
            in m, e.g. 1e-6; 0, the default, is a smooth surface. For a
            Gaussian profile Rq = sqrt(pi/2)*Ra, about 1.25*Ra; Rz has no
            fixed relation to Rq.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropConductingSheet, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropConductingSheet(pset.thisptr)

        if conductivity is not None:
            self.SetConductivity(conductivity)
        if thickness is not None:
            self.SetThickness(thickness)
        if roughness is not None:
            self.SetRoughness(roughness)
        super(CSPropConductingSheet, self).__init__(pset, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = [f'conductivity={_fmt(self.GetConductivity())}', f'thickness={_fmt(self.GetThickness())}']
        if self.GetRoughness() != 0:
            items.append(f'roughness={_fmt(self.GetRoughness())}')
        return items

    def SetConductivity(self, val: float) -> None:
        """
        Set the conductivity.

        Parameters
        ----------
        val : float
            The conductivity, in S/m.
        """
        (<_CSPropConductingSheet*>self._ptr()).SetConductivity(val)

    def GetConductivity(self) -> float:
        """
        Get the conductivity.

        Returns
        -------
        float
            The conductivity, in S/m.
        """
        return (<_CSPropConductingSheet*>self._ptr()).GetConductivity()

    def SetThickness(self, val: float) -> None:
        """
        Set the thickness for 2D primitives, which have none of their own.

        Parameters
        ----------
        val : float
            The thickness, in m.
        """
        (<_CSPropConductingSheet*>self._ptr()).SetThickness(val)

    def GetThickness(self) -> float:
        """
        Get the thickness for 2D primitives, which have none of their own.

        Returns
        -------
        float
            The thickness, in m.
        """
        return (<_CSPropConductingSheet*>self._ptr()).GetThickness()

    def SetRoughness(self, val: float) -> None:
        """
        Set the surface roughness.

        Parameters
        ----------
        val : float
            Surface roughness, the rms height of the surface profile (Rq),
            in m, e.g. 1e-6; 0, the default, is a smooth surface. For a
            Gaussian profile Rq = sqrt(pi/2)*Ra, about 1.25*Ra; Rz has no
            fixed relation to Rq.
        """
        (<_CSPropConductingSheet*>self._ptr()).SetRoughness(val)

    def GetRoughness(self) -> float:
        """
        Get the surface roughness.

        Returns
        -------
        float
            The rms height of the surface profile (Rq), in m; 0 for a smooth
            surface.
        """
        return (<_CSPropConductingSheet*>self._ptr()).GetRoughness()

###############################################################################
cdef class CSPropExcitation(CSProperties):
    """
    A field source.

    What the excitation type means is up to the solver; openEMS uses:

    * 0 : E-field soft excitation
    * 1 : E-field hard excitation
    * 2 : H-field soft excitation
    * 3 : H-field hard excitation
    * 10 : plane wave excitation

    The excitation vector gives the amplitude per direction; a weighting
    function or file can make it depend on the position.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> exc = ContinuousStructure().AddExcitation('port', exc_type=0, exc_val=[0, 0, 1])
    >>> box = exc.AddBox([0, 0, 0], [0, 0, 1])
    >>> exc.GetExcitation().tolist()
    [0.0, 0.0, 1.0]
    """
    def __init__(self, ParameterSet pset, *, exc_type: int | None = None, exc_val: Vec3 | None = None, delay: float | None = None, weight_file: str | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create an excitation; ``csx.AddExcitation(name, exc_type, exc_val,
        ...)`` does the same and adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        exc_type : int, optional
            The excitation type, see the class.
        exc_val : sequence of 3 floats, optional
            The excitation vector.
        delay : float, optional
            Delay of the excitation signal, in s.
        weight_file : str, optional
            An HDF5 file with the spatial weighting, see `SetWeightFile`.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropExcitation, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropExcitation(pset.thisptr)

        if exc_type is not None:
            self.SetExcitType(exc_type)
        if exc_val is not None:
            self.SetExcitation(exc_val)
        if delay is not None:
            self.SetDelay(delay)
        if weight_file is not None:
            self.SetWeightFile(weight_file)
        super(CSPropExcitation, self).__init__(pset, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = [f'exc_type={self.GetExcitType()}', f'exc_val={_fmt(self.GetExcitation())}']
        if self.GetDelay() != 0:
            items.append(f'delay={_fmt(self.GetDelay())}')
        if not self.GetEnabled():
            items.append('enabled=False')
        return items

    def SetExcitType(self, val: int) -> None:
        """
        Set the excitation type.

        Parameters
        ----------
        val : int
            The type, see the class.
        """
        (<_CSPropExcitation*>self._ptr()).SetExcitType(val)

    def GetExcitType(self) -> int:
        """
        Get the excitation type.

        Returns
        -------
        int
            The type, see the class.
        """
        return (<_CSPropExcitation*>self._ptr()).GetExcitType()

    def SetEnabled(self, val: bool) -> None:
        """
        Enable or disable the excitation.

        Parameters
        ----------
        val : bool
            True to enable it.
        """
        (<_CSPropExcitation*>self._ptr()).SetEnabled(val)

    def GetEnabled(self) -> bool:
        """
        Get whether the excitation is enabled.

        Returns
        -------
        bool
            True if enabled.
        """
        return (<_CSPropExcitation*>self._ptr()).GetEnabled()

    def SetExcitation(self, val: Vec3) -> None:
        """
        Set the excitation vector.

        Parameters
        ----------
        val : sequence of 3 floats
            The amplitude per direction.
        """
        CheckVec(val, 'exc_val')
        for n in range(3):
            (<_CSPropExcitation*>self._ptr()).SetExcitation(val[n], n)

    def GetExcitation(self) -> npt.NDArray[np.float64]:
        """
        Get the excitation vector.

        Returns
        -------
        numpy.ndarray
            The amplitude per direction, shape (3,).
        """
        val = np.zeros(3)
        for n in range(3):
            val[n] = (<_CSPropExcitation*>self._ptr()).GetExcitation(n)
        return val

    def SetPropagationDir(self, val: Vec3) -> None:
        """
        Set the direction of propagation, e.g. of a plane wave.

        Parameters
        ----------
        val : sequence of 3 floats
            The direction.
        """
        CheckVec(val, 'propagation direction')
        for n in range(3):
            (<_CSPropExcitation*>self._ptr()).SetPropagationDir(val[n], n)

    def GetPropagationDir(self) -> npt.NDArray[np.float64]:
        """
        Get the direction of propagation.

        Returns
        -------
        numpy.ndarray
            The direction, shape (3,).
        """
        val = np.zeros(3)
        for n in range(3):
            val[n] = (<_CSPropExcitation*>self._ptr()).GetPropagationDir(n)
        return val

    def SetWeightFunction(self, func: Sequence[str]) -> None:
        """
        Set a weighting function per direction, multiplied with the
        excitation vector.

        A function is an expression in ``x``, ``y``, ``z``, ``rho``, ``r``,
        ``a`` and ``t``, see :meth:`CSPropMaterial.SetMaterialWeight`.

        Parameters
        ----------
        func : sequence of 3 str
            One function per direction.

        Raises
        ------
        TypeError
            If a function is not a str.
        """
        CheckVec(func, 'func')
        for n in range(3):
            if not isinstance(func[n], str):
                raise TypeError(f'SetWeightFunction: each function must be a str, got {type(func[n]).__name__}: {func[n]!r}')
            (<_CSPropExcitation*>self._ptr()).SetWeightFunction(func[n].encode('UTF-8'), n)

    def GetWeightFunction(self) -> list[str]:
        """
        Get the weighting functions.

        Returns
        -------
        list of str
            One function per direction.
        """
        func = [None]*3
        for n in range(3):
            func[n] = (<_CSPropExcitation*>self._ptr()).GetWeightFunction(n).decode('UTF-8')
        return func

    def SetWeightFile(self, fileName: str) -> None:
        """
        Set an HDF5 file as the spatial weighting, instead of functions.

        The file holds the datasets ``/x``, ``/y`` (axis vectors) and
        ``/Vx``, ``/Vy`` (transverse field components, shape nx x ny).

        Parameters
        ----------
        fileName : str
            The HDF5 file.

        Raises
        ------
        TypeError
            If `fileName` is not a str.
        """
        if not isinstance(fileName, str):
            raise TypeError(f'SetWeightFile: fileName must be a str, got {type(fileName).__name__}: {fileName!r}')
        (<_CSPropExcitation*>self._ptr()).SetWeightFile(fileName.encode('UTF-8'))

    def GetWeightFile(self) -> str:
        """
        Get the HDF5 weighting file.

        Returns
        -------
        str
            The file, empty if none.
        """
        return (<_CSPropExcitation*>self._ptr()).GetWeightFile().decode('UTF-8')

    def SetWeightOrigin(self, origin: Vec3) -> None:
        """
        Set the origin of the weighting function or file.

        Coordinates are shifted by it before the weighting is evaluated, so
        that a weighting can be given relative to e.g. a port corner. The
        origin is a Cartesian point for any mesh: coordinates are converted
        to Cartesian, shifted, and only then are x/y/z/rho/a/r/t derived,
        so rho and a are measured from this point. On a cylindrical mesh
        use [0, 0, z] to keep the profile on the axis.

        A mode-match probe for the same mode needs the same origin
        (:meth:`CSPropProbeBox.SetModeOrigin`), or the excited and the
        probed mode differ.

        Parameters
        ----------
        origin : sequence of 3 floats
            Cartesian [x, y, z], in drawing units.
        """
        CheckVec(origin, 'origin')
        (<_CSPropExcitation*>self._ptr()).SetWeightOrigin(origin[0], origin[1], origin[2])

    def GetWeightOrigin(self) -> list[float]:
        """
        Get the origin of the weighting.

        Returns
        -------
        list of float
            Cartesian [x, y, z], in drawing units.
        """
        return [(<_CSPropExcitation*>self._ptr()).GetWeightOrigin(n) for n in range(3)]

    def GetWeightedExcitation(self, int ny, coords: Vec3) -> float:
        """
        Evaluate the excitation at a point: the vector times the weighting
        function or file.

        Parameters
        ----------
        ny : int
            The field component, 0, 1 or 2.
        coords : sequence of 3 floats
            Cartesian [x, y, z], in drawing units.

        Returns
        -------
        float
            The weighted amplitude.
        """
        CheckVec(coords, 'coords')
        cdef double c[3]
        c[0] = coords[0]
        c[1] = coords[1]
        c[2] = coords[2]
        return (<_CSPropExcitation*>self._ptr()).GetWeightedExcitation(ny, c)

    def SetFrequency(self, val: float) -> None:
        """
        Set a frequency, e.g. for the compensation of the numerical phase
        velocity of a plane wave.

        Parameters
        ----------
        val : float
            The frequency, in Hz.
        """
        (<_CSPropExcitation*>self._ptr()).SetFrequency(val)

    def GetFrequency(self) -> float:
        """
        Get the frequency.

        Returns
        -------
        float
            The frequency, in Hz.
        """
        return (<_CSPropExcitation*>self._ptr()).GetFrequency()

    def SetDelay(self, val: float) -> None:
        """
        Set the delay of the excitation signal.

        Parameters
        ----------
        val : float
            The delay, in s.
        """
        (<_CSPropExcitation*>self._ptr()).SetDelay(val)

    def GetDelay(self) -> float:
        """
        Get the delay of the excitation signal.

        Returns
        -------
        float
            The delay, in s.
        """
        return (<_CSPropExcitation*>self._ptr()).GetDelay()

###############################################################################
cdef class CSPropProbeBox(CSProperties):
    """
    A probe: a quantity the solver records over its primitive.

    What the probe type means is up to the solver; openEMS uses:

    * 0 : voltage
    * 1 : current
    * 2 : E-field
    * 3 : H-field
    * 10 : waveguide voltage mode matching
    * 11 : waveguide current mode matching

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> probe = ContinuousStructure().AddProbe('ut1', p_type=0, weight=-1)
    >>> box = probe.AddBox([0, 0, 0], [0, 0, 1])
    >>> probe.GetWeighting()
    -1.0
    """
    def __init__(self, ParameterSet pset, *, p_type: int | None = None, weight: float | None = None, norm_dir: int | None = None, frequency: float | Lines | None = None, mode_function: Sequence[str] | None = None, over_sampling: int | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a probe; ``csx.AddProbe(name, p_type, ...)`` does the same
        and adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        p_type : int, optional
            The probe type, see the class; 0 if not set.
        weight : float, optional
            Factor the result is multiplied with, e.g. -1 to flip a
            voltage; 1 if not set.
        norm_dir : int, optional
            Normal direction 0, 1 or 2, needed for a current probe whose
            box is not a sheet.
        frequency : float or sequence of floats, optional
            Frequencies to record in the frequency domain, in Hz.
        mode_function : sequence of 3 str, optional
            Mode function per direction, for mode matching (types 10, 11).
        over_sampling : int, optional
            Oversampling factor; what it means is up to the solver.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropProbeBox, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropProbeBox(pset.thisptr)

        if p_type is not None:
            self.SetProbeType(p_type)
        if weight is not None:
            self.SetWeighting(weight)
        if over_sampling is not None:
            self.SetOverSampling(over_sampling)
        if norm_dir is not None:
            self.SetNormalDir(norm_dir)
        if frequency is not None:
            self.SetFrequency(frequency)
        if mode_function is not None:
            self.SetModeFunction(mode_function)
        super(CSPropProbeBox, self).__init__(pset, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = [f'p_type={self.GetProbeType()}']
        if self.GetWeighting() != 1:
            items.append(f'weight={_fmt(self.GetWeighting())}')
        if self.GetNormalDir() >= 0:
            items.append(f'norm_dir={self.GetNormalDir()}')
        if self.GetFrequencyCount():
            items.append(f'frequencies={self.GetFrequencyCount()}')
        return items

    def SetProbeType(self, val: int) -> None:
        """
        Set the probe type.

        Parameters
        ----------
        val : int
            The type, see the class.
        """
        (<_CSPropProbeBox*>self._ptr()).SetProbeType(val)

    def GetProbeType(self) -> int:
        """
        Get the probe type.

        Returns
        -------
        int
            The type, see the class.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetProbeType()

    def SetWeighting(self, val: float) -> None:
        """
        Set the factor the result is multiplied with.

        Parameters
        ----------
        val : float
            The factor.
        """
        (<_CSPropProbeBox*>self._ptr()).SetWeighting(val)

    def GetWeighting(self) -> float:
        """
        Get the factor the result is multiplied with.

        Returns
        -------
        float
            The factor.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetWeighting()

    def SetOverSampling(self, val: int) -> None:
        """
        Set an oversampling factor; what it means is up to the solver.

        Parameters
        ----------
        val : int
            The factor, -1 for none.
        """
        (<_CSPropProbeBox*>self._ptr()).SetOverSampling(val)

    def GetOverSampling(self) -> int:
        """
        Get the oversampling factor.

        Returns
        -------
        int
            The factor, -1 if none is set.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetOverSampling()

    def SetStartTime(self, val: float) -> None:
        """
        Set the time the recording starts; what it means is up to the
        solver.

        Parameters
        ----------
        val : float
            The start time, 0 by default.
        """
        (<_CSPropProbeBox*>self._ptr()).SetStartTime(val)

    def GetStartTime(self) -> float:
        """
        Get the time the recording starts, see `SetStartTime`.

        Returns
        -------
        float
            The start time.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetStartTime()

    def SetStopTime(self, val: float) -> None:
        """
        Set the time the recording stops; what it means is up to the solver.

        Parameters
        ----------
        val : float
            The stop time, 0 by default.
        """
        (<_CSPropProbeBox*>self._ptr()).SetStopTime(val)

    def GetStopTime(self) -> float:
        """
        Get the time the recording stops, see `SetStopTime`.

        Returns
        -------
        float
            The stop time.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetStopTime()

    def SetNormalDir(self, val: int) -> None:
        """
        Set the normal direction, needed for a current probe whose box is
        not a sheet.

        Parameters
        ----------
        val : int
            0, 1 or 2.
        """
        (<_CSPropProbeBox*>self._ptr()).SetNormalDir(val)

    def GetNormalDir(self) -> int:
        """
        Get the normal direction.

        Returns
        -------
        int
            0, 1 or 2, -1 if not set.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetNormalDir()

    def AddFrequency(self, freq: float | Lines) -> None:
        """
        Add frequencies to record in the frequency domain.

        Parameters
        ----------
        freq : float or sequence of floats
            One frequency or several, in Hz.
        """
        if np.isscalar(freq):
            (<_CSPropProbeBox*>self._ptr()).AddFDSample(freq)
        else:
            for f in freq:
                (<_CSPropProbeBox*>self._ptr()).AddFDSample(f)

    def ClearFrequency(self) -> None:
        """
        Remove all frequencies.
        """
        (<_CSPropProbeBox*>self._ptr()).ClearFDSamples()

    def SetFrequency(self, freq: float | Lines) -> None:
        """
        Set the frequencies to record, replacing those there.

        Parameters
        ----------
        freq : float or sequence of floats
            One frequency or several, in Hz.
        """
        self.ClearFrequency()
        self.AddFrequency(freq)

    def GetFrequency(self) -> npt.NDArray[np.float64]:
        """
        Get the frequencies to record.

        Returns
        -------
        numpy.ndarray
            The frequencies, in Hz.
        """
        cdef vector[double]* _freq = (<_CSPropProbeBox*>self._ptr()).GetFDSamples()
        Nf = _freq.size()
        freq = np.zeros(Nf)
        for n in range(Nf):
            freq[n] = _freq.at(n)
        return freq

    def GetFrequencyCount(self) -> int:
        """
        Get the number of frequencies to record.

        Returns
        -------
        int
            The number of frequencies.
        """
        return (<_CSPropProbeBox*>self._ptr()).CountFDSamples()

    def SetModeFunction(self, mode_fun: Sequence[str]) -> None:
        """
        Set the mode function for mode matching, one expression per
        Cartesian component (see :meth:`CSPropMaterial.SetMaterialWeight`
        for the variables).

        Parameters
        ----------
        mode_fun : sequence of 3 str
            One function per direction.
        """
        CheckVec(mode_fun, 'mode_function')
        for n in range(3):
            (<_CSPropProbeBox*>self._ptr()).SetModeFunction(n, str(mode_fun[n]).encode('UTF-8'))

    def GetModeFunction(self) -> list[str]:
        """
        Get the mode function.

        Returns
        -------
        list of str
            One function per direction.
        """
        return [(<_CSPropProbeBox*>self._ptr()).GetModeFunction(n).decode('UTF-8') for n in range(3)]

    def SetModeFile(self, fileName: str) -> None:
        """
        Set an HDF5 file as the mode profile, instead of a mode function.

        CSXCAD stores the name; the solver reads the file.

        Parameters
        ----------
        fileName : str
            The HDF5 file.

        Raises
        ------
        TypeError
            If `fileName` is not a str.
        """
        if not isinstance(fileName, str):
            raise TypeError(f'SetModeFile: fileName must be a str, got {type(fileName).__name__}: {fileName!r}')
        (<_CSPropProbeBox*>self._ptr()).SetModeFile(fileName.encode('UTF-8'))

    def GetModeFile(self) -> str:
        """
        Get the HDF5 mode file.

        Returns
        -------
        str
            The file, empty if none.
        """
        return (<_CSPropProbeBox*>self._ptr()).GetModeFile().decode('UTF-8')

    def SetModeOrigin(self, origin: Vec3) -> None:
        """
        Set the origin of the mode function or file.

        It works as for an excitation (:meth:`CSPropExcitation.SetWeightOrigin`):
        a Cartesian point for any mesh, rho and a are measured from it. It
        must match the origin of the excitation of the same mode, or the
        excited and the probed mode differ.

        Parameters
        ----------
        origin : sequence of 3 floats
            Cartesian [x, y, z], in drawing units.
        """
        CheckVec(origin, 'origin')
        (<_CSPropProbeBox*>self._ptr()).SetModeOrigin(origin[0], origin[1], origin[2])

    def GetModeOrigin(self) -> list[float]:
        """
        Get the origin of the mode function or file.

        Returns
        -------
        list of float
            Cartesian [x, y, z], in drawing units.
        """
        return [(<_CSPropProbeBox*>self._ptr()).GetModeOrigin(n) for n in range(3)]

###############################################################################
cdef class CSPropDumpBox(CSPropProbeBox):
    """
    A field dump: the solver writes fields over its primitive to files.

    What the dump type, dump mode and file type mean is up to the solver;
    openEMS uses:

    Dump types:

    * 0  : E-field, time domain (default)
    * 1  : H-field, time domain
    * 2  : electric current, time domain
    * 3  : total current density (rot(H)), time domain
    * 4  : D-field (electric flux density), time domain
    * 5  : B-field (magnetic flux density), time domain
    * 10 to 15 : the same in the frequency domain (needs `frequency`)
    * 20 : local SAR, frequency domain
    * 21 : 1g averaged SAR, frequency domain
    * 22 : 10g averaged SAR, frequency domain
    * 29 : raw data for SAR calculations (E-field FD, cell volume,
      conductivity and density)

    Dump modes:

    * 0 : no interpolation (default)
    * 1 : node interpolation
    * 2 : cell interpolation

    File types:

    * 0 : VTK (default)
    * 1 : HDF5 (easier to read in Python, with h5py)

    Notes
    -----
    Interpolation in the openEMS FDTD:

    * no interpolation: the fields sit where the Yee scheme puts them,
      the mesh gives only the E- or the H-nodes; use node or cell
      interpolation, or mind the offset.
    * E-field with node interpolation: normal E-fields on boundaries get a
      false amplitude where the permittivity changes strongly or on metal
      surfaces; use no or cell interpolation.
    * H-field with cell interpolation: normal H-fields on boundaries get a
      false amplitude where the permeability changes strongly; use no or
      node interpolation.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> dump = ContinuousStructure().AddDump('Ef', dump_type=10, frequency=[1e9, 2e9], file_type=1)
    >>> box = dump.AddBox([-10, -10, 0], [10, 10, 0])
    >>> dump.GetFrequencyCount()
    2
    """
    def __init__(self, ParameterSet pset, *, dump_type: int | None = None, dump_mode: int | None = None, file_type: int | None = None, opt_resolution: Vec3 | None = None, sub_sampling: Sequence[int] | None = None, frequency: float | Lines | None = None, p_type: int | None = None, weight: float | None = None, norm_dir: int | None = None, mode_function: Sequence[str] | None = None, over_sampling: int | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a field dump; ``csx.AddDump(name, ...)`` does the same and
        adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        dump_type : int, optional
            What to dump, see the class; 0 (E-field) if not set.
        dump_mode : int, optional
            Interpolation, see the class.
        file_type : int, optional
            File format, see the class.
        opt_resolution : sequence of 3 floats, optional
            Resolution of the dump per direction, in drawing units, instead
            of the mesh.
        sub_sampling : sequence of 3 int, optional
            Dump only every n-th mesh line per direction.
        frequency : float or sequence of floats, optional
            Frequencies to dump, in Hz, for the frequency domain types.
        p_type, weight, norm_dir, mode_function, over_sampling : optional
            As for a probe, see :class:`CSPropProbeBox`.
        name : str, optional
            The name of the property; the solver names the files after it.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropDumpBox, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropDumpBox(pset.thisptr)

        if dump_type is not None:
            self.SetDumpType(dump_type)
        if dump_mode is not None:
            self.SetDumpMode(dump_mode)
        if file_type is not None:
            self.SetFileType(file_type)
        if opt_resolution is not None:
            self.SetOptResolution(opt_resolution)
        if sub_sampling is not None:
            self.SetSubSampling(sub_sampling)
        super(CSPropDumpBox, self).__init__(pset, p_type=p_type, weight=weight, norm_dir=norm_dir, frequency=frequency, mode_function=mode_function, over_sampling=over_sampling, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = [f'dump_type={self.GetDumpType()}', f'dump_mode={self.GetDumpMode()}', f'file_type={self.GetFileType()}']
        if self.GetFrequencyCount():
            items.append(f'frequencies={self.GetFrequencyCount()}')
        return items

    def SetDumpType(self, val: int) -> None:
        """
        Set what to dump.

        Parameters
        ----------
        val : int
            The dump type, see the class.
        """
        (<_CSPropDumpBox*>self._ptr()).SetDumpType(val)

    def GetDumpType(self) -> int:
        """
        Get what to dump.

        Returns
        -------
        int
            The dump type, see the class.
        """
        return (<_CSPropDumpBox*>self._ptr()).GetDumpType()

    def SetDumpMode(self, val: int) -> None:
        """
        Set the interpolation.

        Parameters
        ----------
        val : int
            The dump mode, see the class.
        """
        (<_CSPropDumpBox*>self._ptr()).SetDumpMode(val)

    def GetDumpMode(self) -> int:
        """
        Get the interpolation.

        Returns
        -------
        int
            The dump mode, see the class.
        """
        return (<_CSPropDumpBox*>self._ptr()).GetDumpMode()

    def SetFileType(self, val: int) -> None:
        """
        Set the file format.

        Parameters
        ----------
        val : int
            The file type, see the class.
        """
        (<_CSPropDumpBox*>self._ptr()).SetFileType(val)

    def GetFileType(self) -> int:
        """
        Get the file format.

        Returns
        -------
        int
            The file type, see the class.
        """
        return (<_CSPropDumpBox*>self._ptr()).GetFileType()

    def SetOptResolution(self, val: Vec3) -> None:
        """
        Set the resolution of the dump, instead of the mesh.

        Parameters
        ----------
        val : sequence of 3 floats
            The resolution per direction, in drawing units.
        """
        CheckVec(val, 'opt_resolution')
        for n in range(3):
            (<_CSPropDumpBox*>self._ptr()).SetOptResolution(n, val[n])

    def GetOptResolution(self) -> npt.NDArray[np.float64]:
        """
        Get the resolution of the dump.

        Returns
        -------
        numpy.ndarray
            The resolution per direction, shape (3,), in drawing units.
        """
        val = np.zeros(3)
        for n in range(3):
            val[n] = (<_CSPropDumpBox*>self._ptr()).GetOptResolution(n)
        return val

    def SetSubSampling(self, val: Sequence[int]) -> None:
        """
        Dump only every n-th mesh line.

        Parameters
        ----------
        val : sequence of 3 int
            The step per direction, 1 for every line.
        """
        CheckVec(val, 'sub_sampling')
        for n in range(3):
            (<_CSPropDumpBox*>self._ptr()).SetSubSampling(n, val[n])

    def GetSubSampling(self) -> npt.NDArray[np.float64]:
        """
        Get the sub-sampling.

        Returns
        -------
        numpy.ndarray
            The step per direction, shape (3,).
        """
        val = np.zeros(3)
        for n in range(3):
            val[n] = (<_CSPropDumpBox*>self._ptr()).GetSubSampling(n)
        return val

    def SetMultiGridLevel(self, val: int) -> None:
        """
        Set the multi-grid level to dump; what it means is up to the solver.

        Parameters
        ----------
        val : int
            The level, 0 by default.
        """
        (<_CSPropDumpBox*>self._ptr()).SetMultiGridLevel(val)

    def GetMultiGridLevel(self) -> int:
        """
        Get the multi-grid level to dump, see `SetMultiGridLevel`.

        Returns
        -------
        int
            The level.
        """
        return (<_CSPropDumpBox*>self._ptr()).GetMultiGridLevel()

###############################################################################
cdef class CSPropDispersiveMaterial(CSPropMaterial):
    """
    Base class of the dispersive materials, :class:`CSPropLorentzMaterial`
    and :class:`CSPropDebyeMaterial`; it cannot be created itself.

    A dispersive material is a material plus `order` poles (or relaxation
    terms), each with its own values, set with
    ``SetDispersiveMaterialProperty`` of the material class per order.
    """
    def __init__(self, ParameterSet pset, *, order: int | None = None, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Set what all dispersive materials have; called by the constructors
        of the Lorentz and Debye materials.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        order : int, optional
            The number of poles or relaxation terms.
        epsilon, mue, kappa, sigma, density : optional
            The values of the material itself, see :class:`CSPropMaterial`.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.

        Raises
        ------
        TypeError
            If called for the base class.
        """
        if no_init:
            super(CSPropDispersiveMaterial, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            raise TypeError('CSPropDispersiveMaterial is a base class and cannot be created, use CSPropLorentzMaterial or CSPropDebyeMaterial')
        if order is not None:
            self.SetDispersionOrder(order)
        super(CSPropDispersiveMaterial, self).__init__(pset, epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        return [f'order={self.GetDispersionOrder()}'] + super(CSPropDispersiveMaterial, self)._repr_items()

    def GetDispersionOrder(self) -> int:
        """
        Get the number of poles or relaxation terms.

        Returns
        -------
        int
            The order.
        """
        return  (<_CSPropDispersiveMaterial*>self._ptr()).GetDispersionOrder()

    def SetDispersionOrder(self, val: int) -> None:
        """
        Set the number of poles or relaxation terms.

        Parameters
        ----------
        val : int
            The order.
        """
        return  (<_CSPropDispersiveMaterial*>self._ptr()).SetDispersionOrder(val)

    def _CheckOrder(self, order):
        if order<0 or order>=(<_CSPropDispersiveMaterial*>self._ptr()).GetDispersionOrder():
            raise IndexError(f'dispersion order {order} out of range for a material of order {(<_CSPropDispersiveMaterial*>self._ptr()).GetDispersionOrder()}')

    def GetDispersiveMaterialProperty(self, prop_name: str, order: int) -> float | npt.NDArray[np.float64]:
        """
        Get a value of one pole or relaxation term.

        Parameters
        ----------
        prop_name : str
            The name of the value, see ``SetDispersiveMaterialProperty`` of
            the material class.
        order : int
            The pole or term, from 0.

        Returns
        -------
        float or numpy.ndarray
            A float for an isotropic material, else the three values,
            shape (3,).

        Raises
        ------
        IndexError
            If `order` is out of range.
        ValueError
            For an unknown `prop_name`.
        """
        self._CheckOrder(order)
        if (<_CSPropMaterial*>self._ptr()).GetIsotropy():
            return self._GetDispersiveMaterialPropertyDir(prop_name, order, 0)
        val = np.zeros(3)
        for n in range(3):
            val[n] = self._GetDispersiveMaterialPropertyDir(prop_name, order, n)
        return val

    def _GetDispersiveMaterialPropertyDir(self, prop_name, order, ny):
        raise ValueError(f'unknown dispersive material property {prop_name!r}')

    def _SetDispersiveMaterialProperty(self, order, **kw):
        """ Set values of one pole or term; the subclasses name them. """
        self._CheckOrder(order)
        for prop_name in kw:
            val = kw[prop_name]
            if val is None:
                continue
            if np.ndim(val)==0:
                self._SetDispersiveMaterialPropertyDir(prop_name, order, 0, val)
                continue
            CheckVec(val, prop_name)
            for n in range(3):
                self._SetDispersiveMaterialPropertyDir(prop_name, order, n, val[n])

    def _SetDispersiveMaterialPropertyDir(self, prop_name, order, ny, val):
        raise ValueError(f'unknown dispersive material property {prop_name!r}')

    def GetDispersiveMaterialWeight(self, prop_name: str, order: int) -> str | list[str]:
        """
        Get a weighting function of one pole or relaxation term.

        Parameters
        ----------
        prop_name : str
            The name of the value, see ``SetDispersiveMaterialProperty`` of
            the material class.
        order : int
            The pole or term, from 0.

        Returns
        -------
        str or list of str
            One function for an isotropic material, else three.

        Raises
        ------
        IndexError
            If `order` is out of range.
        ValueError
            For an unknown `prop_name`.
        """
        self._CheckOrder(order)
        if (<_CSPropMaterial*>self._ptr()).GetIsotropy():
            return self._GetDispersiveMaterialWeightDir(prop_name, order, 0).decode('UTF-8')
        val = ['', '', '']
        for n in range(3):
            val[n] = self._GetDispersiveMaterialWeightDir(prop_name, order, n).decode('UTF-8')
        return val

    def _GetDispersiveMaterialWeightDir(self, prop_name, order, ny):
        raise ValueError(f'unknown dispersive material property {prop_name!r}')

    def _SetDispersiveMaterialWeight(self, order, **kw):
        """ Set weighting functions of one pole or term; the subclasses name them. """
        self._CheckOrder(order)
        for prop_name in kw:
            val = kw[prop_name]
            if val is None:
                continue
            if isinstance(val, str):
                self._SetDispersiveMaterialWeightDir(prop_name, order, 0, val)
                continue
            CheckVec(val, prop_name)
            for n in range(3):
                self._SetDispersiveMaterialWeightDir(prop_name, order, n, val[n])

    def _SetDispersiveMaterialWeightDir(self, prop_name, order, ny, val):
        raise ValueError(f'unknown dispersive material property {prop_name!r}')

###############################################################################
cdef class CSPropLorentzMaterial(CSPropDispersiveMaterial):
    """
    A Drude/Lorentz material: `order` poles, each with a plasma frequency, a
    pole frequency (0 for a Drude pole) and a relaxation time, for epsilon
    and for mue.

    Examples
    --------
    A Drude metal with one pole:

    >>> from CSXCAD import ContinuousStructure
    >>> from CSXCAD.CSProperties import CSPropLorentzMaterial
    >>> csx = ContinuousStructure()
    >>> drude = CSPropLorentzMaterial(csx.GetParameterSet(), order=1, name='drude')
    >>> drude.SetDispersiveMaterialProperty(0, eps_plasma=2e15, eps_relax=1e-14)
    >>> csx.AddProperty(drude)
    >>> drude.GetDispersiveMaterialProperty('eps_plasma', 0)
    2000000000000000.0
    """
    def __init__(self, ParameterSet pset, *, order: int | None = None, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a Lorentz material; add it to a structure with
        ``csx.AddProperty(prop)``.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, e.g. ``csx.GetParameterSet()``.
        order : int, optional
            The number of poles.
        epsilon, mue, kappa, sigma, density : optional
            The values of the material itself, see :class:`CSPropMaterial`.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropLorentzMaterial, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropLorentzMaterial(pset.thisptr)

        super(CSPropLorentzMaterial, self).__init__(pset, order=order, epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density, name=name, color=color, alpha=alpha)

    def SetDispersiveMaterialProperty(self, order: int, *, eps_plasma: Scalar3 | None = None, eps_pole_freq: Scalar3 | None = None, eps_relax: Scalar3 | None = None, mue_plasma: Scalar3 | None = None, mue_pole_freq: Scalar3 | None = None, mue_relax: Scalar3 | None = None) -> None:
        """
        Set values of one pole; those not given stay as they are.

        Parameters
        ----------
        order : int
            The pole, from 0.
        eps_plasma, mue_plasma : float or sequence of 3 floats, optional
            Plasma frequency, in Hz.
        eps_pole_freq, mue_pole_freq : float or sequence of 3 floats, optional
            Pole frequency, in Hz; 0 for a Drude pole.
        eps_relax, mue_relax : float or sequence of 3 floats, optional
            Relaxation time, in s.

        Raises
        ------
        IndexError
            If `order` is out of range.
        """
        self._SetDispersiveMaterialProperty(order, eps_plasma=eps_plasma, eps_pole_freq=eps_pole_freq, eps_relax=eps_relax, mue_plasma=mue_plasma, mue_pole_freq=mue_pole_freq, mue_relax=mue_relax)

    def SetDispersiveMaterialWeight(self, order: int, *, eps_plasma: str | Sequence[str] | None = None, eps_pole_freq: str | Sequence[str] | None = None, eps_relax: str | Sequence[str] | None = None, mue_plasma: str | Sequence[str] | None = None, mue_pole_freq: str | Sequence[str] | None = None, mue_relax: str | Sequence[str] | None = None) -> None:
        """
        Set weighting functions of one pole, see
        :meth:`CSPropMaterial.SetMaterialWeight`.

        Parameters
        ----------
        order : int
            The pole, from 0.
        eps_plasma, eps_pole_freq, eps_relax, mue_plasma, mue_pole_freq, mue_relax : str or sequence of 3 str, optional
            One function, or one per direction.

        Raises
        ------
        IndexError
            If `order` is out of range.
        """
        self._SetDispersiveMaterialWeight(order, eps_plasma=eps_plasma, eps_pole_freq=eps_pole_freq, eps_relax=eps_relax, mue_plasma=mue_plasma, mue_pole_freq=mue_pole_freq, mue_relax=mue_relax)

    def _GetDispersiveMaterialPropertyDir(self, prop_name, order, ny):
        if prop_name == 'eps_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetEpsPlasmaFreq(order, ny)
        elif prop_name == 'eps_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetEpsLorPoleFreq(order, ny)
        elif prop_name == 'eps_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetEpsRelaxTime(order, ny)
        elif prop_name == 'mue_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetMuePlasmaFreq(order, ny)
        elif prop_name == 'mue_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetMueLorPoleFreq(order, ny)
        elif prop_name == 'mue_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetMueRelaxTime(order, ny)
        else:
            CSPropDispersiveMaterial._GetDispersiveMaterialPropertyDir(self, prop_name, order, ny)

    def _SetDispersiveMaterialPropertyDir(self, prop_name, order, ny, val):
        if prop_name == 'eps_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetEpsPlasmaFreq(order, val, ny)
        elif prop_name == 'eps_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetEpsLorPoleFreq(order, val, ny)
        elif prop_name == 'eps_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetEpsRelaxTime(order, val, ny)
        elif prop_name == 'mue_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetMuePlasmaFreq(order, val, ny)
        elif prop_name == 'mue_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetMueLorPoleFreq(order, val, ny)
        elif prop_name == 'mue_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetMueRelaxTime(order, val, ny)
        else:
            CSPropDispersiveMaterial._SetDispersiveMaterialPropertyDir(self, prop_name, order, ny, val)

    def _GetDispersiveMaterialWeightDir(self, prop_name, order, ny):
        if prop_name == 'eps_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetEpsPlasmaFreqWeightFunction(order, ny)
        elif prop_name == 'eps_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetEpsLorPoleFreqWeightFunction(order, ny)
        elif prop_name == 'eps_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetEpsRelaxTimeWeightFunction(order, ny)
        elif prop_name == 'mue_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetMuePlasmaFreqWeightFunction(order, ny)
        elif prop_name == 'mue_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetMueLorPoleFreqWeightFunction(order, ny)
        elif prop_name == 'mue_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).GetMueRelaxTimeWeightFunction(order, ny)
        else:
            CSPropDispersiveMaterial._GetDispersiveMaterialWeightDir(self, prop_name, order, ny)

    def _SetDispersiveMaterialWeightDir(self, prop_name, order, ny, val):
        val = val.encode('UTF-8')
        if prop_name == 'eps_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetEpsPlasmaFreqWeightFunction(order, val, ny)
        elif prop_name == 'eps_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetEpsLorPoleFreqWeightFunction(order, val, ny)
        elif prop_name == 'eps_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetEpsRelaxTimeWeightFunction(order, val, ny)
        elif prop_name == 'mue_plasma':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetMuePlasmaFreqWeightFunction(order, val, ny)
        elif prop_name == 'mue_pole_freq':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetMueLorPoleFreqWeightFunction(order, val, ny)
        elif prop_name == 'mue_relax':
            return (<_CSPropLorentzMaterial*>self._ptr()).SetMueRelaxTimeWeightFunction(order, val, ny)
        else:
            CSPropDispersiveMaterial._SetDispersiveMaterialWeightDir(self, prop_name, order, ny, val)

###############################################################################
cdef class CSPropDebyeMaterial(CSPropDispersiveMaterial):
    """
    A Debye material: `order` relaxation terms, each with a permittivity
    step `eps_delta` and a relaxation time `eps_relax`; `epsilon` is the
    permittivity at infinite frequency.

    Examples
    --------
    >>> from CSXCAD import ContinuousStructure
    >>> from CSXCAD.CSProperties import CSPropDebyeMaterial
    >>> csx = ContinuousStructure()
    >>> water = CSPropDebyeMaterial(csx.GetParameterSet(), order=1, epsilon=5, name='water')
    >>> water.SetDispersiveMaterialProperty(0, eps_delta=75, eps_relax=8e-12)
    >>> csx.AddProperty(water)
    >>> water.GetDispersiveMaterialProperty('eps_delta', 0)
    75.0
    """
    def __init__(self, ParameterSet pset, *, order: int | None = None, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a Debye material; add it to a structure with
        ``csx.AddProperty(prop)``.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, e.g. ``csx.GetParameterSet()``.
        order : int, optional
            The number of relaxation terms.
        epsilon : float or sequence of 3 floats, optional
            Relative permittivity at infinite frequency.
        mue, kappa, sigma, density : optional
            The other values of the material, see :class:`CSPropMaterial`.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropDebyeMaterial, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropDebyeMaterial(pset.thisptr)

        super(CSPropDebyeMaterial, self).__init__(pset, order=order, epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density, name=name, color=color, alpha=alpha)

    def SetDispersiveMaterialProperty(self, order: int, *, eps_delta: Scalar3 | None = None, eps_relax: Scalar3 | None = None) -> None:
        """
        Set values of one relaxation term; those not given stay as they are.

        Parameters
        ----------
        order : int
            The term, from 0.
        eps_delta : float or sequence of 3 floats, optional
            Step of the relative permittivity.
        eps_relax : float or sequence of 3 floats, optional
            Relaxation time, in s.

        Raises
        ------
        IndexError
            If `order` is out of range.
        """
        self._SetDispersiveMaterialProperty(order, eps_delta=eps_delta, eps_relax=eps_relax)

    def SetDispersiveMaterialWeight(self, order: int, *, eps_delta: str | Sequence[str] | None = None, eps_relax: str | Sequence[str] | None = None) -> None:
        """
        Set weighting functions of one relaxation term, see
        :meth:`CSPropMaterial.SetMaterialWeight`.

        Parameters
        ----------
        order : int
            The term, from 0.
        eps_delta, eps_relax : str or sequence of 3 str, optional
            One function, or one per direction.

        Raises
        ------
        IndexError
            If `order` is out of range.
        """
        self._SetDispersiveMaterialWeight(order, eps_delta=eps_delta, eps_relax=eps_relax)

    def _GetDispersiveMaterialPropertyDir(self, prop_name, order, ny):
        if prop_name == 'eps_delta':
            return (<_CSPropDebyeMaterial*>self._ptr()).GetEpsDelta(order, ny)
        elif prop_name == 'eps_relax':
            return (<_CSPropDebyeMaterial*>self._ptr()).GetEpsRelaxTime(order, ny)
        else:
            CSPropDispersiveMaterial._GetDispersiveMaterialPropertyDir(self, prop_name, order, ny)

    def _SetDispersiveMaterialPropertyDir(self, prop_name, order, ny, val):
        if prop_name=='eps_delta':
            (<_CSPropDebyeMaterial*>self._ptr()).SetEpsDelta(order, val, ny)
        elif prop_name=='eps_relax':
            (<_CSPropDebyeMaterial*>self._ptr()).SetEpsRelaxTime(order, val, ny)
        else:
            CSPropDispersiveMaterial._SetDispersiveMaterialPropertyDir(self, prop_name, order, ny, val)

    def _GetDispersiveMaterialWeightDir(self, prop_name, order, ny):
        if prop_name=='eps_delta':
            return (<_CSPropDebyeMaterial*>self._ptr()).GetEpsDeltaWeightFunction(order, ny)
        elif prop_name=='eps_relax':
            return (<_CSPropDebyeMaterial*>self._ptr()).GetEpsRelaxTimeWeightFunction(order, ny)
        else:
            CSPropDispersiveMaterial._GetDispersiveMaterialWeightDir(self, prop_name, order, ny)

    def _SetDispersiveMaterialWeightDir(self, prop_name, order, ny, val):
        val = val.encode('UTF-8')
        if prop_name=='eps_delta':
            (<_CSPropDebyeMaterial*>self._ptr()).SetEpsDeltaWeightFunction(order, val, ny)
        elif prop_name=='eps_relax':
            (<_CSPropDebyeMaterial*>self._ptr()).SetEpsRelaxTimeWeightFunction(order, val, ny)
        else:
            CSPropDispersiveMaterial._SetDispersiveMaterialWeightDir(self, prop_name, order, ny, val)

###############################################################################
cdef class CSPropDiscMaterial(CSPropMaterial):
    """
    A discrete material read from an HDF5 file: a voxel grid of material
    indices, each mapping to epsilon, mue, kappa, sigma and density.

    The file has a root attribute ``Version`` (2.0 or higher), the dataset
    ``/DiscData`` (uint8, shape (nz-1, ny-1, nx-1)) with the attributes
    ``DB_Size``, ``epsR``, ``mueR``, ``kappa``, ``sigma``, ``density`` (one
    value per index), and the mesh ``/mesh/x``, ``/mesh/y``, ``/mesh/z``.
    The file is read on first use. A coordinate is looked up by undoing the
    transformation (`SetTransform`), dividing by `scale`, and finding its
    voxel in the mesh.
    """
    def __init__(self, ParameterSet pset, *, filename: str | None = None, filetype: int | None = None, scale: float | None = None, use_db_background: bool | None = None, epsilon: Scalar3 | None = None, mue: Scalar3 | None = None, kappa: Scalar3 | None = None, sigma: Scalar3 | None = None, density: float | None = None, name: str | None = None, color: Color | None = None, alpha: int = 255, no_init: bool = False):
        """
        Create a discrete material; ``csx.AddDiscMaterial(name, ...)`` does
        the same and adds it to the structure.

        Parameters
        ----------
        pset : ParameterSet
            Parameter set, for values given as expressions.
        filename : str, optional
            The HDF5 file, see the class.
        filetype : int, optional
            0 for HDF5, the only format; set with `filename` if not given.
        scale : float, optional
            Factor from the file's mesh to drawing units; 1 if not set.
        use_db_background : bool, optional
            Index 0 is a material from the file (True, the default), not
            the background.
        epsilon, mue, kappa, sigma, density : optional
            Values of the material itself, see :class:`CSPropMaterial`.
        name : str, optional
            The name of the property.
        color : str or sequence of int, optional
            Fill and edge colour for display.
        alpha : int
            Opacity for `color`, 0 to 255.
        no_init : bool
            Internal: create the Python object without a C++ object.
        """
        if no_init:
            super(CSPropDiscMaterial, self).__init__(pset, no_init=True)
            return
        if not self.thisptr:
            _check_pset(pset)
            self.thisptr = <_CSProperties*> new _CSPropDiscMaterial(pset.thisptr)
        if filename is not None:
            self.SetFilename(filename)
        if filetype is not None:
            self.SetFileType(filetype)
        elif filename is not None:
            self.SetFileType(0)  # HDF5 is the only supported format
        if scale is not None:
            self.SetScale(scale)
        if use_db_background is not None:
            self.SetUseDataBaseForBackground(use_db_background)
        super(CSPropDiscMaterial, self).__init__(pset, epsilon=epsilon, mue=mue, kappa=kappa, sigma=sigma, density=density, name=name, color=color, alpha=alpha)

    def _repr_items(self):
        items = [f'filename={self.GetFilename()!r}']
        if self.GetScale() != 1:
            items.append(f'scale={_fmt(self.GetScale())}')
        return items + super(CSPropDiscMaterial, self)._repr_items()

    def SetFilename(self, fn: str) -> None:
        """
        Set the HDF5 file.

        Parameters
        ----------
        fn : str
            The file, see the class.
        """
        (<_CSPropDiscMaterial*>self._ptr()).SetFilename(fn.encode('UTF-8'))

    def GetFilename(self) -> str:
        """
        Get the HDF5 file.

        Returns
        -------
        str
            The file.
        """
        return (<_CSPropDiscMaterial*>self._ptr()).GetFilename().decode('UTF-8')

    def SetFileType(self, ftype: int) -> None:
        """
        Set the file type.

        Parameters
        ----------
        ftype : int
            0 for HDF5, the only format.
        """
        (<_CSPropDiscMaterial*>self._ptr()).SetFileType(ftype)

    def GetFileType(self) -> int:
        """
        Get the file type.

        Returns
        -------
        int
            0 for HDF5.
        """
        return (<_CSPropDiscMaterial*>self._ptr()).GetFileType()

    def SetScale(self, val: float) -> None:
        """
        Set the factor from the file's mesh to drawing units.

        Parameters
        ----------
        val : float
            The factor.
        """
        (<_CSPropDiscMaterial*>self._ptr()).SetScale(val)

    def GetScale(self) -> float:
        """
        Get the factor from the file's mesh to drawing units.

        Returns
        -------
        float
            The factor.
        """
        return (<_CSPropDiscMaterial*>self._ptr()).GetScale()

    def SetUseDataBaseForBackground(self, val: bool) -> None:
        """
        Set whether index 0 is a material from the file or the background.

        Parameters
        ----------
        val : bool
            True: index 0 is a material from the file.
        """
        (<_CSPropDiscMaterial*>self._ptr()).SetUseDataBaseForBackground(val)

    def GetUseDataBaseForBackground(self) -> bool:
        """
        Get whether index 0 is a material from the file.

        Returns
        -------
        bool
            True if it is.
        """
        return (<_CSPropDiscMaterial*>self._ptr()).GetUseDataBaseForBackground()

    def GetTransform(self) -> CSTransform:
        """
        Get the transformation of the voxel grid, creating an empty one if
        there is none.

        Returns
        -------
        CSTransform
            The transformation, applied to the voxel grid before `scale`.
        """
        return CSTransform.fromPtr((<_CSPropDiscMaterial*>self._ptr()).GetTransform())

    def SetTransform(self, CSTransform transform) -> None:
        """
        Set the transformation of the voxel grid.

        The property takes the transformation over; use
        ``transform.copy()`` first to keep one of your own.

        Parameters
        ----------
        transform : CSTransform or None
            The transformation, None to remove it.
        """
        if transform is None:
            (<_CSPropDiscMaterial*>self._ptr()).SetTransform(NULL)
        else:
            (<_CSPropDiscMaterial*>self._ptr()).SetTransform(transform.thisptr)
            # C++ ownership just changed, so the wrapper has to pick it up
            transform._owner = resolve_owner(transform.thisptr)

    def ReadFile(self) -> bool:
        """
        Read the HDF5 file now, instead of on first use.

        Returns
        -------
        bool
            True on success.
        """
        return (<_CSPropDiscMaterial*>self._ptr()).ReadFile()

    def GetEpsilonWeighted(self, int ny, coords: Vec3) -> float:
        """
        Get the relative permittivity at a point.

        Parameters
        ----------
        ny : int
            The direction, 0, 1 or 2.
        coords : sequence of 3 floats
            The point, in drawing units.

        Returns
        -------
        float
            The value of the voxel there.
        """
        CheckVec(coords, 'coords')
        cdef double c[3]
        c[0] = coords[0]; c[1] = coords[1]; c[2] = coords[2]
        return (<_CSPropDiscMaterial*>self._ptr()).GetEpsilonWeighted(ny, c)

    def GetMueWeighted(self, int ny, coords: Vec3) -> float:
        """
        Get the relative permeability at a point.

        Parameters
        ----------
        ny : int
            The direction, 0, 1 or 2.
        coords : sequence of 3 floats
            The point, in drawing units.

        Returns
        -------
        float
            The value of the voxel there.
        """
        CheckVec(coords, 'coords')
        cdef double c[3]
        c[0] = coords[0]; c[1] = coords[1]; c[2] = coords[2]
        return (<_CSPropDiscMaterial*>self._ptr()).GetMueWeighted(ny, c)

    def GetKappaWeighted(self, int ny, coords: Vec3) -> float:
        """
        Get the electric conductivity at a point.

        Parameters
        ----------
        ny : int
            The direction, 0, 1 or 2.
        coords : sequence of 3 floats
            The point, in drawing units.

        Returns
        -------
        float
            The value of the voxel there, in S/m.
        """
        CheckVec(coords, 'coords')
        cdef double c[3]
        c[0] = coords[0]; c[1] = coords[1]; c[2] = coords[2]
        return (<_CSPropDiscMaterial*>self._ptr()).GetKappaWeighted(ny, c)

    def GetSigmaWeighted(self, int ny, coords: Vec3) -> float:
        """
        Get the magnetic conductivity at a point.

        Parameters
        ----------
        ny : int
            The direction, 0, 1 or 2.
        coords : sequence of 3 floats
            The point, in drawing units.

        Returns
        -------
        float
            The value of the voxel there, in Ohm/m.
        """
        CheckVec(coords, 'coords')
        cdef double c[3]
        c[0] = coords[0]; c[1] = coords[1]; c[2] = coords[2]
        return (<_CSPropDiscMaterial*>self._ptr()).GetSigmaWeighted(ny, c)

    def GetDensityWeighted(self, coords: Vec3) -> float:
        """
        Get the density at a point.

        Parameters
        ----------
        coords : sequence of 3 floats
            The point, in drawing units.

        Returns
        -------
        float
            The value of the voxel there, in kg/m^3.
        """
        CheckVec(coords, 'coords')
        cdef double c[3]
        c[0] = coords[0]; c[1] = coords[1]; c[2] = coords[2]
        return (<_CSPropDiscMaterial*>self._ptr()).GetDensityWeighted(c)

    def GetPolyDataModel(self) -> tuple[npt.NDArray[np.float64], npt.NDArray[np.int64]]:
        """
        Get the surface between the discrete material and the background,
        e.g. for display. Reads the file if necessary.

        Returns
        -------
        points : numpy.ndarray
            Shape (N, 3): the points, in drawing units, with scale and
            transformation applied.
        quads : numpy.ndarray
            Shape (M, 4): the point indices of each surface quad.

        Both are empty if the file has no valid data.
        """
        cdef vector[double] points
        cdef vector[int] quads
        (<_CSPropDiscMaterial*>self._ptr()).GetPolyDataModel(points, quads)
        pts = np.array(points, dtype=np.float64).reshape(-1, 3)
        return pts, np.array(quads, dtype=np.int64).reshape(-1, 4)

RegisterWrapperFactory(PROPERTY, CSProperties._from_address)
