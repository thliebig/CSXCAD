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
Helpers shared by the CSXCAD modules: direction names and argument checks.
"""

import numpy as np

def _fmt(v):
    """ Short text of a number or of numbers, for the reprs. """
    if np.ndim(v) == 0:
        return '{:g}'.format(float(v))
    return '[' + ', '.join(_fmt(x) for x in v) + ']'

def CheckNyDir(ny: Direction) -> int:
    """
    Translate a direction into its index 0, 1 or 2.

    Parameters
    ----------
    ny : {0, 1, 2, 'x', 'y', 'z', 'r', 'a'}
        0, 1 or 2, or a name: ``'x'``, ``'y'``, ``'z'`` in Cartesian
        coordinates, ``'r'``, ``'a'``, ``'z'`` in cylindrical coordinates.

    Returns
    -------
    int
        The direction index.

    Raises
    ------
    ValueError
        If `ny` is not one of the above.
    """
    CARTESIAN_COORDINATES = ('x','y','z')
    CYLINDRICAL_COORDINATES = ('r','a','z')
    if ny in [0, 1, 2]:
        return ny
    elif ny in CARTESIAN_COORDINATES:
        return CARTESIAN_COORDINATES.index(ny)
    elif ny in CYLINDRICAL_COORDINATES:
        return CYLINDRICAL_COORDINATES.index(ny)
    else:
        raise ValueError(f'Invalid direction `{ny}`, valid directions are {(0,1,2)}, or {CARTESIAN_COORDINATES} in Cartesian coordinates or {CYLINDRICAL_COORDINATES} in cylindrical coordinates.')

def GetMultiDirs(dirs: str) -> list[int] | None:
    """
    Translate a set of directions into their indices.

    Parameters
    ----------
    dirs : str
        Direction names in any order, e.g. ``'xy'``, ``'zr'``, or ``'all'``.

    Returns
    -------
    list of int or None
        The sorted direction indices, None for an unknown combination.

    Raises
    ------
    TypeError
        If `dirs` is not a str.
    """
    if not isinstance(dirs, str):
        raise TypeError(f'dirs must be a str such as \'xy\' or \'all\', got {type(dirs).__name__}: {dirs!r}')
    dirs = ''.join(sorted(dirs))
    if dirs == 'all' or dirs == 'xyz' or dirs == 'arz':
        return [0, 1, 2]
    elif dirs == 'x' or dirs == 'r':
        return [0,]
    elif dirs == 'y' or dirs == 'a':
        return [1,]
    elif dirs == 'z':
        return [2,]
    elif dirs == 'xy' or dirs == 'ar':
        return [0, 1]
    elif dirs == 'yz' or dirs == 'az':
        return [1, 2]
    elif dirs == 'xz' or dirs == 'rz':
        return [0, 2]

def CheckVec(vec, name: str = 'vector', n: int = 3):
    """
    Check that an argument holds `n` values, with a message that names it.

    Parameters
    ----------
    vec : sequence or array
        The argument to check.
    name : str
        Its name, for the message.
    n : int
        The number of values it must have.

    Returns
    -------
    sequence or array
        `vec` itself.

    Raises
    ------
    TypeError
        If `vec` is not a sequence.
    ValueError
        If `vec` does not have `n` values.
    """
    try:
        size = len(vec)
    except TypeError:
        raise TypeError(f'{name} must be a list, tuple or array of {n} numbers, got {type(vec).__name__}: {vec!r}') from None
    if size != n:
        raise ValueError(f'{name} must have {n} values, got {size}: {vec!r}')
    return vec

# ---------------------------------------------------------------------------
# Wrapper factory per CSObject::ObjectKind, filled by the wrapper modules on
# import. Used to resolve the owner of a C++ object to its python wrapper, see
# CSObject.pxd and CSObject::GetOwner().
_WRAPPER_FACTORIES = {}

def RegisterWrapperFactory(kind, factory):
    """ Register the factory building a wrapper from an address, for one ObjectKind. """
    _WRAPPER_FACTORIES[int(kind)] = factory

def WrapperFromAddress(addr, kind):
    """ Wrapper for the C++ object at `addr`, which is of the given ObjectKind. """
    factory = _WRAPPER_FACTORIES.get(int(kind), None)
    if factory is None:
        return None
    return factory(addr)
