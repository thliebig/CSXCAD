# CSXCAD

CSXCAD describes 3D geometry and what it is made of: dielectrics, metals,
lumped elements, and the excitations, probes and field dumps of a
simulation. A model is saved as XML. CSXCAD is the geometry and material
description of the [openEMS](https://openems.de) FDTD electromagnetic
field solver, and usable on its own, e.g. as the input of a solver of your
own.

This is the Python interface. The wheels carry the C++ library, so nothing
else needs to be installed:

```bash
pip install CSXCAD
```

## Example

A copper strip on a substrate, meshed, queried and saved:

```python
from CSXCAD import ContinuousStructure

csx = ContinuousStructure()

# properties: what the parts are made of
substrate = csx.AddMaterial('FR4', epsilon=4.3)
copper = csx.AddMetal('copper')

# primitives: where they are (here in mm); the higher priority wins
substrate.AddBox(start=[-20, -10, 0], stop=[20, 10, 1.6], priority=0)
copper.AddBox(start=[-20, -1.5, 1.6], stop=[20, 1.5, 1.6], priority=10)

# a rectilinear mesh in mm, refined to cells of at most 0.5 mm
csx.DefineGrid({'x': [-20, 20], 'y': [-10, -1.5, 1.5, 10], 'z': [0, 1.6]},
               unit=1e-3, smooth_mesh_res=0.5)

print(csx.GetPropertyByCoordPriority([0, 0, 1.6]).GetName())  # copper
print(csx.GetPropertyByCoordPriority([0, 5, 1.0]).GetName())  # FR4

csx.Write2XML('microstrip.xml')
```

## What it covers

- **Properties**: materials (permittivity, permeability, conductivity, also
  as functions of space or from an HDF5 file), metals (perfect or of finite
  conductivity), lumped elements, excitations, probes, field dumps
- **Primitives**: boxes, cylinders, spheres and their shells, polygons
  (flat, extruded, rotated), curves, wires, polyhedra (also from STL and
  PLY files), each with its own translation, rotation and scaling
- **Meshes**: rectilinear, in Cartesian or cylindrical coordinates, with
  smoothly graded mesh lines
- **XML**: `Write2XML()` and `ReadFromXML()`, the same format as the
  Octave/MATLAB interface of CSXCAD

## Wheels

Python 3.10 and newer on Linux (x86_64 and aarch64, glibc 2.28+ and musl),
macOS 11+ (Apple silicon and Intel) and Windows (x64, and ARM64 from Python
3.11). Elsewhere pip builds the source package, which needs CMake, a C++17
compiler and HDF5.

## With openEMS

openEMS is not on PyPI yet. Installed from source, it needs the CSXCAD
built along with it, not this package: see the
[install guide](https://docs.openems.de/en/stable/install/index.html).

## Licence

LGPL-3.0-or-later. The wheels also contain fparser (LGPL-3.0), TinyXML
(zlib), HDF5 (BSD-style) and zlib; their licence texts are in the wheel.

## Links

- [Python API](https://docs.openems.de/en/stable/python/CSXCAD/CSXCAD_API.html)
- [Changelog](https://github.com/thliebig/CSXCAD/blob/master/CHANGELOG.md)
- [Source](https://github.com/thliebig/CSXCAD) and
  [issues](https://github.com/thliebig/CSXCAD/issues)
- [Forum](https://github.com/thliebig/openEMS-Project/discussions)
