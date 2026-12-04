"""
Calls as scripts write them. CI also type checks this file against the
stubs, so a type in a signature that is too narrow fails there:

    mypy --strict test_typing.py
"""

import unittest

import numpy as np

from CSXCAD import ContinuousStructure
from CSXCAD.CSProperties import ABCtype, LEtype
from CSXCAD.CSRectGrid import CoordinateSystem
from CSXCAD.Utilities import CheckNyDir


class Test_Typing(unittest.TestCase):
    def test_common_calls(self) -> None:
        csx = ContinuousStructure(CoordSystem=CoordinateSystem.CARTESIAN)
        mesh = {'x': [0.0, 1.0], 'y': [0.0, 1.0], 'z': [0.0, 1.0]}
        grid = csx.DefineGrid(mesh, unit=1e-3)
        for n in range(3):
            self.assertEqual(len(grid.GetLines(n)), 2)
        grid.GetLines(CheckNyDir('x'))

        metal = csx.AddMetal('metal')
        box = metal.AddBox(np.arange(3), np.arange(3) + 1)
        box.SetCoordinateSystem(csx.GetCoordInputType())
        op = 'Translate'
        box.AddTransform(op, [1, 0, 0])

        csx.AddLumpedElement('R', ny='z', R=50, LEtype=LEtype.LE_SERIES)
        csx.AddAbsorbingBC('abc', AbsorbingBoundaryType=ABCtype.MUR_1ST)
        self.assertEqual(len(csx.GetAllProperties()), 3)


if __name__ == '__main__':
    unittest.main()
