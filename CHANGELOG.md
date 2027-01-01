# CSXCAD Changelog

Notable, user-visible changes in CSXCAD. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow
`0.MINOR.PATCH`.

CSXCAD is an independent library and is versioned independently of openEMS.
The rendered version of this file, together with the openEMS changelog, is part
of the [openEMS documentation](https://docs.openems.de/).

**When you change something user-visible, add a bullet under `Unreleased` in the
same commit**, creating that section if it is not there — it exists only while
there are unreleased changes. It becomes the next release entry.

## Unreleased

### Added

- Python: type hints ship with the package (stubs and `py.typed`), so
  editors and type checkers know every method, keyword and return type;
  every docstring documents its arguments with their units, and
  `help(CSXCAD)` explains the model in a page.
- Python: `print(csx)` shows the whole model as a tree, properties with
  their primitives and the mesh; properties, primitives, the mesh and
  transformations show their main values when printed.
- `ConductingSheet` has an optional surface roughness, the rms height of
  the surface profile (Rq): `AddConductingSheet(..., roughness=)` in Python,
  a `'Roughness'` argument in Matlab. Without one the XML stays as before.
- `GetTriangles()` gives the surface of a primitive as triangles, in C++ and
  Python: closed and oriented outwards for a solid, curved surfaces within a
  given tolerance, the transformation applied. Polygons whose edges touch or
  cross come out as `IsInside()` counts them. `GetLines()` and `GetPoints()`
  give what has no surface, e.g. curves and boxes which are a line or a point.
- `Metal` and `ConductingSheet` can be marked as seamless: the surface has
  no gaps when it is meshed, a sheet stays open at its rim, a solid is
  closed. `AddMetal(..., seamless=True)` in Python, `'Seamless',1` in Matlab;
  not set, it is up to the solver, and the XML stays as before.
- `CSPropDiscMaterial::GetPolyDataModel()` returns the discrete-material
  surface as plain point and quad arrays, in structure coordinates or in the
  mesh coordinates of the data file, and as numpy arrays in Python.
- `GetBoundBoxDimension()` of a primitive: the number of axes along which
  its bounding box extends, e.g. 2 for a sheet in a plane.
- C++: `CSPrimitives::GetDescription()` gives the type, ID and property of a
  primitive for messages. The warning about an unused primitive uses it and now
  says which one it is.
- A warning if two primitives of equal priority but different properties share a
  point, e.g. in the face between two layers of a board. It names one such pair,
  which should get different priorities; two metals do not count.
  `WarnUnusedPrimitves()` prints it, after a lookup that marks the primitives it
  finds as used.
- C++: `GetPrimitivesByBoundBox()` can search among given primitives instead of
  all, e.g. for many boxes within a larger one.

### Changed

- The Python bindings need Python 3.6 or newer (was 3.4), the oldest version
  CI still tests; CentOS 7 and Ubuntu 14.04 are no longer tested.
- matplotlib is no longer required: colours in hex (`'#ff0000'`, `'#f00'`)
  work without it, colour names such as `'red'` still need it.
- Python: wrong input raises a `ValueError` or `TypeError`, not an
  `AssertionError` or a bare `Exception`; for vectors and directions the
  message names the argument and what it needs.
- Python: constructors, `Add...` methods and `SetMaterialProperty()` name
  their keyword arguments, so `help()` lists them and a misspelled one raises
  `TypeError`; a stray positional argument is an error (it was ignored).
- Python: `CSPrimPolyhedronReader.GetFilename()` returns a `str` (was
  `bytes`), `CSPrimitives.Update()` its message as plain text.
- Python: `DefineGrid()` leaves the dict it is given unchanged; it smoothed
  the lines in it.
- Python: `SmoothMeshLines()` raises `TypeError` for an unknown keyword
  argument; it ignored it.
- Three different values for a material, e.g. `epsilon=[2, 2, 4]` in Python or
  `'Epsilon',[2 2 4]` in Matlab, make it anisotropic. Without
  `SetIsotropy(False)` or `'Isotropy',0` only the first one counted, for all
  directions; results change for scripts that did not set it.
- C++: `CSPropDiscMaterial::CreatePolyDataModel()` is removed, use
  `GetPolyDataModel()`.
- Polyhedron vertices are double precision (were single), also when read
  from an ASCII STL or a PLY file. C++: `CSPrimPolyhedron::AddVertex()` takes
  and `GetVertex()` returns `double`.
- The inside of a polyhedron (also one read from an STL or PLY file) is found
  more robustly. Its surface counts as inside, as for a box, and so does a
  point within the drawing tolerance of it (`SetDrawingTolerance()`, now also
  in Python; openEMS sets it from the mesh). No face is dropped any more:
  bodies that touch, overlap or lie inside each other, cavities, faces of more
  than three corners and surfaces with small holes work. Results change for
  models with mesh lines on a polyhedron's surface, which used to be metal or
  not at random.
- **All primitives obey the drawing tolerance:** a point within it of a box,
  cylinder, sphere, shell, wire, polygon, linear or rotational polygon counts
  as inside, so coordinates rounded in the XML or computed (e.g. `sin(pi)`
  instead of 0) still meet the mesh lines they were meant for. The tolerance
  is a length also along the angle of cylindrical coordinates and for scaled
  primitives. The surface of spheres, spherical shells, wires and the stop
  angle of a rotational polygon now count as inside too, as for boxes, and so
  do the corners of polygons. User-defined primitives ignore the tolerance.
- The material at a point is found faster when it has no weighting function.
  C++: `ContinuousStructure::GetPropertyByCoordPriority()` takes the list of
  primitives as `const std::vector<CSPrimitives*>&`; rebuild code that uses
  it.
- Polygons and linear polygons report their bounding box as exact (unless
  transformed or in cylindrical coordinates), so `GetPrimitivesByBoundBox()`
  leaves them out of boxes they miss; it kept every polygon. This speeds up
  the openEMS setup of models with many polygons (1600 polygons: 1276 s to
  48 s). `GetObjectArea()` and `InsertEdges2Grid()` now include them.
- Polygons with many vertices are much faster: `IsInside()` only looks at the
  edges near the point.
- Matlab: `AddConductingSheet` falls back to `AddMetal` only for a zero
  conductivity, no longer for a zero thickness, and no longer warns about
  the range of conductivity and thickness.
- Models with many primitives are built, read and deleted much faster. The time
  grew with the square of the number of primitives of a property.

### Fixed

- C++: `CSProperties::AddPrimitive()` of a primitive that belonged to another
  property, and so `ReplaceProperty()`, left it without an owner. After
  `TakePrimitive()` it still used its old property when deleted.
- With more than 16 primitives, the result where primitives of equal priority
  overlap or touch depended on the compiler and on the number of primitives: an
  unrelated box could change it. It no longer does. Such primitives still need
  different priorities; which of them counts is not defined.
- A broken PLY file for a polyhedron could crash or give wrong faces; it now
  fails, and the message says what is wrong. ASCII STL files with upper-case
  keywords, facets of more than three corners, or no `endsolid` now load.
- Primitives added from Python (or C++) to a structure with cylindrical
  coordinates (`CoordSystem=1`) were tested as if the mesh were Cartesian,
  so the geometry came out wrong; the XML they wrote, and with it a file read
  back, was right.
- In a cylindrical mesh a box, or the part of it, given at angles outside of
  the mesh was lost, e.g. one from -20 to 20 degrees in a mesh from 0 to 360:
  the part below 0 was missing.
- A single value for an anisotropic material, e.g. `kappa=5` in Python or
  `'Kappa',5` in Matlab, holds for all directions; it was set for x only. The
  same goes for weighting functions and for Lorentz and Debye materials.
- A material weighting function with a comma, e.g. `pow(z-5,2)`, was lost or
  gave a syntax error when the XML was read; the same for an expression with a
  comma in a transformation.
- A user-defined primitive tested from several threads at once could give
  wrong results.
- Python: a primitive whose arguments are rejected, e.g. `AddBox()` with two
  coordinates, is no longer left behind in its property.
- Python: `CSPrimPolyhedronReader` also recognises `.STL` and `.PLY` files in
  upper case.
- Python: `SmoothMeshLines()` no longer splits cells that exceed `max_res` only
  by a rounding error: `SmoothMeshLines([0, 10, 25], 0.1)` gave 294 cells, not
  250, and `SmoothMeshLines([0.1, 0.4], 0.1)` gave 4, not 3. Meshes that had
  such cells get fewer lines.
- `GetDimension()` of a revolved polygon is 3 (was 2), and its bounding box
  covers the body instead of its profile. An open polyhedron is 2 (was 3), a
  multi box of flat boxes 2 (was 3); also shells without a width, cylinders
  without a length and a wire around a single point were wrong.
- A wire given in cylindrical coordinates (`CoordSystem=1`) was partly
  missing, cut off by a wrong bounding box.
- `CSRectGrid::IncreaseResolution()` skipped the last direction of a mesh with
  a single line in another one, and ignored factors above 9.
- `Write2XML()` wrote coordinates, frequencies and most other numbers with
  only 6 or 7 significant digits, so a structure read back from its XML
  could differ from the one written: e.g. a box placed exactly on mesh
  lines moved off them. Every number now reads back as the same value; plain
  numbers stay short (`0.1`).
- `ReadFromXML()` read some numbers (the drawing unit, the background
  material, probe weights and times) as 0 in a program whose locale uses a
  decimal comma, e.g. a Qt application in a German locale. Numbers are now
  read and written with a decimal point whatever the locale, also where the
  `en_US.UTF-8` locale is not installed.
- Matlab: `AddPolyhedron()` kept only 9 significant digits of the vertices. It
  now keeps 15, as for all other numbers.
- A discrete material with more than 2^32 voxels could crash or return
  wrong materials.
- A discrete material or mode file with an attribute of the wrong length,
  e.g. a material table longer than `DB_Size`, could crash; it is rejected
  now.

### Build

- C++17 is now required (was C++11), e.g. GCC 8 or newer, also for the
  Python bindings.
- VTK, CGAL and Boost (and with them GMP and MPFR) are no longer needed.
- The library is named after the minor version, `libCSXCAD.so.0.x` (was
  `.so.0`), as a minor release can change its binary interface: rebuild
  openEMS and anything else linked against it.
- `pip install .` in the repository root builds a self-contained Python
  package (Python 3.10 or newer) that carries the library, fparser and
  TinyXML, for wheels. `pip install ./python` still builds against an
  installed library.
- Building the Python bindings from source needs Cython 3.0 or newer; where
  the distribution ships an older one, install it with `pip install cython`.
  The wheels need no Cython.
- Windows: including the CSXCAD headers no longer raises MSVC warning C4251
  (standard library members in exported classes), they disable it.

## 0.7.0 — 2026-10-09

### Added

- **Waveguide mode excitation and probe from an HDF5 mode file.** The new
  `CSModeData` class reads a 2-D mode field (`Vx`/`Vy`) from HDF5 and
  interpolates it bilinearly; the generic components serve both excitation and
  probe. Octave: `SetExcitationWeightFile.m` and the `ModeFileName` argument of
  `AddProbe.m`. Python: `GetWeightedExcitation()`.
- **New property `CSPropAbsorbingBC`** describing an absorbing boundary
  condition on a primitive, including Python bindings and geometry display.
- **Lumped RLC elements**: `CSPropLumpedElement` gained parallel and series
  R/L/C combinations, with Python support.
- **Djordjevic-Sarkar material model** for Octave/Matlab:
  `AddDjordjevicSarkarMaterial.m` and `CalcDjordjevicSarkarApprox.m`.
- **Python API for classes that were C++-only**: `CSBackgroundMaterial`,
  `CSPropDiscMaterial` (including coordinate/data queries and
  `SetTransform()`/`GetTransform()`) and `CSPrimMultiBox`.
- Copying support: `GetCopy()` on properties and primitives, and
  `CSTransform.copy()`.
- An excitation can be enabled and disabled (`SetEnabled()`/`GetEnabled()`).
- `SetCoordInputType()`/`GetCoordInputType()` on `CSProperties`, and colour and
  visibility accessors, from Python.
- `matlab/WriteCSX.m`, a user-friendly wrapper around `struct_2_xml`.
- `python/examples/StaticSolver.py`, a small electrostatic field solver example.
- Test suites: Python unit tests under `python/tests/` (including XML
  round-trip and wrapper-lifetime tests) and C++ tests under `tests/`, both run
  from CTest and CI.
- **Per-probe/dump `OverSampling` factor.** `CSPropProbeBox`, and thus
  `CSPropDumpBox`, can carry an optional integer oversampling factor, which
  CSXCAD stores and serializes but leaves the simulator to interpret — see the
  openEMS changelog. Octave: the `OverSampling` key of
  `AddProbe.m`/`AddDump.m`. Python: `over_sampling=` or
  `SetOverSampling()`/`GetOverSampling()`.

### Changed

- **Object lifetime (#83).** A new `CSObject` base class gives every object a
  destruction callback, an owner and a kind. Python wrappers no longer go stale:
  a wrapper whose C++ object has been destroyed raises `RuntimeError` instead of
  operating on freed memory, and `GetProperty()` no longer returns a wrapper of
  the wrong type after an address has been reused. `ContinuousStructure` now
  frees its C++ instance instead of leaking it. See *Upgrade notes*.
- **Mesh lines are always sorted and free of duplicates.** Sorting is deferred
  to the next read access, so an increasing `AddDiscLine()` costs nothing.
  `Sort()` and the `sorted` argument of `GetLines()`/`Write2XML()` are
  deprecated and have no effect any more. This also fixes `Snap2LineNumber()`,
  which returned garbage for lines added out of order. From Python, `GetLine()`
  now raises `IndexError` instead of returning `0` and accepts negative indices.
- The `INVALID` value was removed from the `CSPropLumpedElement` type enum.
- **Python packaging modernised**: `pyproject.toml`, installable with `pip`,
  dynamic versioning via `setuptools_scm`. The environment variable
  `OPENEMS_INSTALL_PATH` was renamed to `CSXCAD_INSTALL_PATH`, and the virtual
  environment now lives in `$CSXCAD_INSTALL_PATH/venv`.
- Octave/Matlab docstrings were reformatted as Markdown so that the online
  function reference can be generated from them.

### Fixed

- Python: `SetMaterialProperty()` and `SetDispersiveMaterialProperty()` accept
  numpy scalars, e.g. an element indexed from an array. `SetMaterialWeight()`
  and `SetDispersiveMaterialWeight()` no longer split a three-character `str`
  subclass into one weighting function per direction.
- XML writing is no longer affected by the numeric locale — under locales with a
  decimal comma the written files were malformed.
- `SmoothMeshLines` preserves user-supplied lines exactly through the symmetric
  reconstruction path, which perturbed them by about one ULP and silently
  dropped zero-thickness PEC primitives (openEMS-Project #470). A
  `check_symmetry` flag disables symmetry detection, and loop termination
  tolerates floating-point noise.
- A missing `RectilinearGrid` in `ReadFromXML()` is no longer fatal; an empty
  grid is valid.
- `CSRectGrid::Clone()` no longer drops the mesh type.
- Discrete materials: backward-compatible XML reading restored, data loaded
  before the VTK surface model is built, surfaces touching the data-set boundary
  are rendered, and `filetype` defaults to HDF5 in the Python binding when a
  filename is given.
- Serialisation fixes: `bVisible` is written; Lorentz material weights are
  encoded correctly; `Scale` and probe values are no longer truncated to `int`;
  the `CSPrimMultiBox` type name `Multi Box` produced invalid XML and is now
  `MultiBox`; `CSPropProbeBox` wrote a wrong `NormDir`/`uiNumber`.
- Polyhedron face handling, rotational-polygon copy initialisation, property
  copy constructors and dispersive-material handling.
- Assorted memory leaks, null dereferences and XML-safety problems found in
  code review.
- Windows: `CSBackgroundMaterial` symbols are exported, and the DLL is installed
  to `bin/`.
- `hdf5.h` is no longer pulled in by the public headers.
- `IsInside()` of cylinders, cylindrical shells, polygons, linear and
  rotational polygons and wires no longer returns `False` everywhere when the
  primitive was created or changed without a following `Update()`, e.g. from
  Python. Several setters also left the cached bounding box stale.

### Build

- C++11 is now required, and CMake 3.1 or newer.
- Boost is no longer a dependency.
- CGAL 6 is supported, and VTK is located with a modern `find_package()`.
- Windows builds via vcpkg manifest, with MSVC and clang-cl under Visual
  Studio 2022.
- CI covers Linux, macOS, FreeBSD and Windows and runs the smoke test and both
  test suites.

### Upgrade notes

- **Rebuild all components together.** Every class deriving from `CSObject`
  changed its layout. The soname is unchanged and will not catch a partial
  rebuild.
- A Python script that used a wrapper after its C++ object had been destroyed
  now stops with a `RuntimeError`. It previously appeared to work while reading
  freed memory. This is the one change users are most likely to notice.
- `Sort()` and `sorted=` are accepted but do nothing; mesh lines are always
  sorted. Code that relied on retrieving lines in insertion order needs to be
  adapted.
- Set `CSXCAD_INSTALL_PATH` where `OPENEMS_INSTALL_PATH` was used for the Python
  module.

## Older releases

Releases v0.5.2 (2014-08-16) through v0.6.3 (2023-10-22) were not recorded here.
See the [commit history](https://github.com/thliebig/CSXCAD/commits/master) or
compare two tags, for example
[`v0.6.2...v0.6.3`](https://github.com/thliebig/CSXCAD/compare/v0.6.2...v0.6.3).

The entries below are the original `NEWS` file, kept verbatim.

### v0.5.1

- matlab interface: throw an error when re-adding an already existing property (fix)

### v0.5.0

- new file-format for discrete materials
- new create function for discrete materials
- fix for curve primitive in cylindrical coordinates
- full multi-pole Lorentz/Drude/Debye material models
- extensive code-cleanup
- bug fixes
