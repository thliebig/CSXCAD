# -*- coding: utf-8 -*-
#
# Shortcut CSXCAD import

"""
CSXCAD: 3D geometry and materials for electromagnetic simulation.

A model is a :class:`ContinuousStructure`. In it, *properties* say what
something is: a material, a metal, a lumped element, an excitation, a
probe, a field dump. *Primitives* say where it is: a box, cylinder, sphere,
polygon, wire, polyhedron. Every primitive belongs to one property; create
properties with ``csx.Add...`` and their primitives with ``prop.Add...``.
Where primitives of different properties overlap, the higher ``priority``
wins. With equal priorities the result is not defined (CSXCAD's own lookup
takes the property added first, a solver that sorts by priority may take
either), so give overlapping primitives different priorities.

Units: coordinates and lengths are in drawing units; the mesh's delta unit
is one drawing unit in metres, e.g. ``csx.DefineGrid(mesh, unit=1e-3)``
for mm. Material values are SI: ``kappa`` in S/m, ``sigma`` in Ohm/m,
``density`` in kg/m^3; ``epsilon`` and ``mue`` are relative. Transformations
take angles in degrees unless ``deg=False``; cylindrical coordinates have
the angle in radians.

Coordinates: Cartesian (x, y, z), or cylindrical (r, a, z) with
``ContinuousStructure(CoordSystem=1)``. A direction is 0, 1, 2 or
``'x'``, ``'y'``, ``'z'`` (``'r'``, ``'a'``, ``'z'``).

Mesh: lines per direction (``csx.GetGrid()``, a
:class:`CSXCAD.CSRectGrid.CSRectGrid`); ``csx.DefineGrid`` sets them in one
go, :func:`CSXCAD.SmoothMeshLines.SmoothMeshLines` fills in lines.

XML: ``csx.Write2XML(file)`` and ``csx.ReadFromXML(file)``, the format the
Octave/MATLAB interface of CSXCAD writes too.

Checking: ``print(csx)`` shows the whole model as a tree, properties with
their primitives and the mesh; the repr of a property, primitive, mesh or
transformation shows its main values.

Examples
--------
>>> from CSXCAD import ContinuousStructure
>>> csx = ContinuousStructure()
>>> fr4 = csx.AddMaterial('FR4', epsilon=4.3)
>>> sub = fr4.AddBox([-20, -10, 0], [20, 10, 1.6])
>>> strip = csx.AddMetal('copper').AddBox([-20, -1.5, 1.6], [20, 1.5, 1.6], priority=10)
>>> grid = csx.DefineGrid({'x': [-20, 20], 'y': [-10, 10], 'z': [0, 1.6]}, unit=1e-3, smooth_mesh_res=1)
>>> csx.GetPropertyByCoordPriority([0, 0, 1.6]).GetName()
'copper'

Type names in the signatures:

* ``Vec3``: three floats, as a list, tuple or numpy array
* ``Scalar3``: a float, or three, one per direction
* ``Lines``: floats, as a list, tuple or numpy array
* ``Points2``, ``Points3``: two or three sequences of floats, shape (2, N)
  or (3, N)
* ``Direction``: 0, 1, 2, ``'x'``, ``'y'``, ``'z'``, ``'r'`` or ``'a'``
* ``CoordSystemType``: 0 (Cartesian) or 1 (cylindrical), or a
  ``CoordinateSystem`` of :mod:`CSXCAD.CSRectGrid`
* ``Color``: ``'#rrggbb'``, ``'#rgb'``, (R, G, B) or a colour name
* ``PathLike``: a str or ``os.PathLike``

Modules: :mod:`CSXCAD.CSXCAD` (the structure), :mod:`CSXCAD.CSProperties`,
:mod:`CSXCAD.CSPrimitives`, :mod:`CSXCAD.CSRectGrid`,
:mod:`CSXCAD.CSTransform`, :mod:`CSXCAD.SmoothMeshLines`,
:mod:`CSXCAD.ParameterObjects`.
"""

AppCSXCAD_BIN = 'AppCSXCAD'

import os

# The self-contained package (wheels) carries libCSXCAD and the libraries it
# needs in lib/; built against an installed libCSXCAD, it has no lib/.
_lib_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lib')
_BUNDLED = os.path.isdir(_lib_dir)

if os.name == 'nt' and _BUNDLED:
    os.add_dll_directory(_lib_dir)
elif os.name == 'nt':
    _install_path = os.environ.get('CSXCAD_INSTALL_PATH', None)
    if _install_path is None:
        # openEMS is the primary user of CSXCAD, check if it has set an install path (fallback)
        _install_path = os.environ.get('OPENEMS_INSTALL_PATH', None)
    if _install_path and os.path.exists(_install_path):
        try:  # to use Python 3.8's DLL handling
            os.add_dll_directory(_install_path)
        except AttributeError:  # <3.8, use PATH
            if _install_path not in os.environ['PATH']:
                os.environ['PATH'] += os.pathsep + _install_path

        AppCSXCAD_BIN = os.path.join(_install_path, 'AppCSXCAD')

try:
    from importlib.metadata import version
    __version__ = version("CSXCAD")
except ImportError:
    try:
        from CSXCAD.__fallback_version__ import __fallback_version__
        __version__ = __fallback_version__
    except ImportError:
        __version__ = "0.0.0"

from CSXCAD.CSXCAD import ContinuousStructure
