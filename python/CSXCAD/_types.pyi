"""
Type names in the signatures of CSXCAD, for type checkers only.

The annotations in the .pyx files are documentation: Cython 3 keeps them
as text (annotation_typing is off), so nothing imports this module at run
time; a docstring spells out each type in its Parameters section. An older
Cython compiles annotations as expressions, which is why the build needs
Cython 3.0. In a plain .py module, which Python 3.6 runs, quote these names
(``x: 'Vec3'``), or the import fails with a NameError.
"""

import os
from typing import Literal, Sequence, TypeAlias

import numpy as np
import numpy.typing as npt

from CSXCAD.CSRectGrid import CoordinateSystem

# three numbers, as a list, tuple or numpy array: a point or a vector
Vec3: TypeAlias = Sequence[float] | npt.NDArray[np.floating | np.integer]
# a float for all three directions, or three, one per direction
Scalar3: TypeAlias = float | Vec3
# numbers in one direction, e.g. mesh lines or the coordinates of points
Lines: TypeAlias = Sequence[float] | npt.NDArray[np.floating | np.integer]
# points as two or three sequences of numbers, shape (2, N) or (3, N)
Points2: TypeAlias = Sequence[Lines] | npt.NDArray[np.floating | np.integer]
Points3: TypeAlias = Sequence[Lines] | npt.NDArray[np.floating | np.integer]
# a direction by index, 0, 1 or 2, or by name: 'x', 'y', 'z', or 'r' (radius),
# 'a' (angle), 'z'; any int or str passes here and the value is checked at
# run time, as a Literal would reject a name held in a variable
Direction: TypeAlias = int | np.integer | str
# 0 or CoordinateSystem.CARTESIAN, 1 or CoordinateSystem.CYLINDRICAL
CoordSystemType: TypeAlias = Literal[0, 1] | CoordinateSystem
# '#rrggbb', '#rgb', (R, G, B) or a colour name
Color: TypeAlias = str | Sequence[int]
PathLike: TypeAlias = str | os.PathLike[str]
# a colour of the viewer (CSXCAD.Viewer): a name, '#rrggbb', '#rrggbbaa', or
# RGB(A) as floats in 0..1 or as ints in 0..255
ViewColor: TypeAlias = str | Sequence[float]
# a bounding box (xmin, xmax, ymin, ymax, zmin, zmax)
Bounds: TypeAlias = tuple[float, float, float, float, float, float]
