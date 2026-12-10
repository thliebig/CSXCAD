"""
Viewer calls as scripts write them. CI also type checks this file, in the
job with the viewer's packages, so a type in a signature that is too narrow
fails there:

    mypy --strict test_viewer_typing.py
"""

import os
import shutil
import tempfile
import unittest

from CSXCAD import ContinuousStructure

try:
    from CSXCAD.Viewer.Core import OffscreenBackend
    OffscreenBackend()
    HAS_GL = True
except (ImportError, RuntimeError):
    HAS_GL = False


def _Structure() -> ContinuousStructure:
    csx = ContinuousStructure()
    csx.AddMaterial('FR4', epsilon=4.3).AddBox([-20, -10, 0], [20, 10, 1.6])
    csx.AddMetal('copper').AddBox([-20, -1.5, 1.6], [20, 1.5, 1.6], priority=10)
    csx.DefineGrid({'x': [-20, 20], 'y': [-10, 10], 'z': [0, 1.6]}, unit=1e-3, smooth_mesh_res=1)
    return csx


@unittest.skipUnless(HAS_GL, 'no viewer: vtk or offscreen OpenGL missing')
class Test_ViewerTyping(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.mkdtemp()

    def tearDown(self) -> None:
        shutil.rmtree(self.tmp)

    def test_common_calls(self) -> None:
        from CSXCAD.Viewer import Viewer
        v = Viewer(_Structure(), offscreen=True, view='iso', render_mode='solid+edges')
        with v.Batch() as b:
            b.SetPropertyColor('copper', fill='#b87333', opacity=0.8)
            b.SetBackground(('white', (0.8, 0.8, 1.0)))
            b.SetGrid(planes={'z': dict(position=1.6)}, opacity=0.5)
            b.SetClip(normal='z', position=0.8)
        v.SetClip(None)
        v.Isolate(['FR4', 'copper'])
        v.Isolate(None)
        v.Focus('copper', view='+z')
        v.SetVisible('properties', True)
        state = v.GetState(changed=True)
        v.SetState(state, camera=v.GetCamera())

        desc = v.Describe()
        self.assertEqual(sorted(p['name'] for p in desc['properties']), ['FR4', 'copper'])
        self.assertIn('copper', v.Describe('text'))
        self.assertEqual(v.Capture(size=(160, 120)).shape[:2], (120, 160))
        self.assertEqual(v.Screenshot(os.path.join(self.tmp, 'iso.png')), os.path.join(self.tmp, 'iso.png'))
        tiles = v.RenderViews(os.path.join(self.tmp, 'views.png'), views=['iso', '+z'], tile_size=(160, 120))
        self.assertEqual(len(tiles), 2)
        files = v.Export('stl', os.path.join(self.tmp, 'stl'))['files']
        self.assertTrue(all(os.path.isfile(f) for f in files))

    def test_figure(self) -> None:
        try:
            from matplotlib.figure import Figure
        except ImportError:
            self.skipTest('matplotlib not available')
        from CSXCAD.Viewer import Viewer
        fig = Figure()
        ax = fig.add_subplot()
        ax.plot([1.0, 2.0, 3.0], [-3.0, -20.0, -5.0], label='S11')
        ax.set_xlabel('f (GHz)')
        v = Viewer(_Structure(), offscreen=True)
        vf = v.AddFigure(fig, name='S-parameters')
        self.assertEqual(vf.GetCurves(), ['S11'])
        self.assertEqual(vf.GetData()['curves'][0]['name'], 'S11')
        self.assertEqual(list(v.GetFigures()), ['S-parameters'])
        files = v.SaveFigures(self.tmp, data=True)
        self.assertEqual([os.path.basename(f) for f in files], ['S-parameters.png'])


if __name__ == '__main__':
    unittest.main()
