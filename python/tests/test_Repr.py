import inspect
import unittest

from CSXCAD import ContinuousStructure, CSPrimitives, CSProperties


class Test_Repr(unittest.TestCase):
    def setUp(self):
        self.csx = ContinuousStructure()
        self.fr4 = self.csx.AddMaterial('FR4', epsilon=4.3)
        self.box = self.fr4.AddBox([0, 0, 0], [10, 5, 1.5], priority=3)
        self.csx.DefineGrid({'x': [0, 10], 'y': [0, 5], 'z': [0, 1.5]}, unit=1e-3)

    def test_repr_shows_values(self):
        self.assertEqual(repr(self.fr4), "CSPropMaterial('FR4', epsilon=4.3, primitives=1)")
        self.assertEqual(repr(self.box),
                         "CSPrimBox(start=[0, 0, 0], stop=[10, 5, 1.5], priority=3, property='FR4')")
        self.assertEqual(repr(self.csx.GetGrid()),
                         'CSRectGrid(x=2 lines [0 .. 10], y=2 lines [0 .. 5], z=2 lines [0 .. 1.5], unit=0.001)')
        self.assertEqual(repr(self.csx), 'ContinuousStructure(properties=1, primitives=1, grid=2x2x2, unit=0.001)')

    def test_str_is_the_tree(self):
        self.assertEqual(str(self.csx).splitlines(), [
            repr(self.csx),
            "  CSPropMaterial('FR4', epsilon=4.3, primitives=1)",
            "    CSPrimBox(start=[0, 0, 0], stop=[10, 5, 1.5], priority=3)",
            '  ' + repr(self.csx.GetGrid()),
        ])

    def test_repr_of_every_class(self):
        pset = self.csx.GetParameterSet()
        for mod, base, args in ((CSProperties, CSProperties.CSProperties, (pset,)),
                                (CSPrimitives, CSPrimitives.CSPrimitives, (pset, self.fr4))):
            for name, cls in vars(mod).items():
                if inspect.isclass(cls) and issubclass(cls, base) and cls not in (base, CSProperties.CSPropDispersiveMaterial):
                    with self.subTest(name):
                        self.assertTrue(repr(cls(*args)).startswith(name + '('))

    def test_repr_of_deleted_object(self):
        self.csx.DeleteProperty(self.fr4)
        self.assertEqual(repr(self.box), '<CSPrimBox, deleted>')


if __name__ == '__main__':
    unittest.main()
