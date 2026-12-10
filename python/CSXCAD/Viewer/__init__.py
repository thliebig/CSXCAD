# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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

"""CSXCAD.Viewer
Viewer for CSXCAD structures, based on VTK.

The core needs only ``vtk`` besides CSXCAD's own dependencies; the optional GUI
(:mod:`CSXCAD.Viewer.GUI`) adds ``PySide6``. Everything is imported lazily:
``import CSXCAD.Viewer`` loads neither VTK nor Qt. Imported before the first
matplotlib figure, it lets matplotlib start Qt the way the GUI needs it (X11,
also on Wayland, and PySide6), so the GUI can show up after the figures.

Examples
--------
Show a structure, with a view baked into the script:

>>> from CSXCAD.Viewer import Show
>>> Show(CSX, render_mode='solid+edges', camera=dict(position=(-80, -120, 90)))

Only where vtk is installed (a script that also runs without it, e.g.
with matplotlib figures instead):

>>> from CSXCAD.Viewer import Viewer, HaveViewer
>>> viewer = Viewer(CSX) if HaveViewer() else None

Render images without a window:

>>> from CSXCAD.Viewer import Viewer
>>> v = Viewer(CSX, offscreen=True)
>>> v.RenderViews('all_sides.png')
>>> print(v.Describe('text'))
"""

import sys
from typing import TYPE_CHECKING

__all__ = ['Show', 'Viewer', 'ViewItem', 'Exec', 'HaveViewer']

if TYPE_CHECKING:   # imported by __getattr__ at run time, for type checkers here
    from CSXCAD.Viewer.Core import Show, Viewer
    from CSXCAD.Viewer.Scene import ViewItem


def __getattr__(name):
    if name in ('Show', 'Viewer'):
        if not HaveViewer():
            # importable without vtk, for scripts that check HaveViewer();
            # calling it says what to install
            return _Missing(name)
        from CSXCAD.Viewer import Core
        return getattr(Core, name)
    if name == 'ViewItem':
        _NeedVTK()
        from CSXCAD.Viewer.Scene import ViewItem
        return ViewItem
    raise AttributeError("module 'CSXCAD.Viewer' has no attribute '{}'".format(name))


def HaveViewer() -> bool:
    """ HaveViewer()

    True if the viewer can be used: the Python packages ``vtk`` and
    ``matplotlib`` are installed (its window needs ``PySide6`` and a display
    too). ``Viewer`` and ``Show`` can be imported without them; calling them
    raises an ImportError that says what to install.

    >>> viewer = Viewer(CSX) if HaveViewer() else None
    """
    try:
        _NeedVTK()
    except ImportError:
        return False
    return True


def _Missing(name):
    """ A stand-in for `name` without vtk: raises the ImportError of
    :func:`_NeedVTK` when called. """
    def missing(*args, **kwargs):
        _NeedVTK()
        from CSXCAD.Viewer import Core   # installed meanwhile
        return getattr(Core, name)(*args, **kwargs)
    missing.__name__ = missing.__qualname__ = name
    return missing


def _NeedVTK():
    """ Raise an ImportError that says what to install if vtk is missing: it
    is not a dependency of CSXCAD (the extras [viewer] and [gui] of the
    wheels bring it), nor is matplotlib (colours, figures). """
    import importlib.util
    for module, package in (('vtkmodules', 'vtk'), ('matplotlib', 'matplotlib')):
        if importlib.util.find_spec(module) is None:
            raise ImportError('the CSXCAD viewer needs the Python packages vtk and matplotlib, and '
                              'PySide6 for its window: pip install vtk matplotlib PySide6-Essentials '
                              '(missing: {})'.format(package), name=module)


def _PrepareQt():
    """ Before anything starts Qt (e.g. a matplotlib figure), make it use
    X11, on Wayland through XWayland, which VTK's render window needs (Wayland
    stays the fallback), and matplotlib's Qt backend use PySide6 like the
    viewer. Only with vtk and PySide6 installed (the GUI needs both);
    explicit settings are kept. """
    import os
    import sys
    import importlib.util
    if importlib.util.find_spec('vtkmodules') is None or importlib.util.find_spec('PySide6') is None:
        return
    if 'PySide6.QtWidgets' in sys.modules:
        from PySide6.QtWidgets import QApplication
        if QApplication.instance() is not None:
            return
    os.environ.setdefault('QT_API', 'pyside6')
    if sys.platform.startswith('linux') and os.environ.get('DISPLAY'):
        os.environ.setdefault('QT_QPA_PLATFORM', 'xcb;wayland')


# at import: a script importing the viewer early can show the GUI after its
# matplotlib figures
_PrepareQt()


def Exec() -> None:
    """ Exec()

    Run the GUI event loop until the last viewer window is closed, after
    ``Show(block=False)``; Ctrl-C in the terminal closes them. The pyplot
    windows of the script stay usable meanwhile. (``plt.show()`` waits only
    while a pyplot window of its own is open, not for the viewer.)
    """
    from CSXCAD.Viewer import GUI
    return GUI.Exec()


if sys.version_info < (3, 7):
    # no module __getattr__ before Python 3.7: import them now if vtk is there
    try:
        _NeedVTK()
        from CSXCAD.Viewer.Core import Show, Viewer  # noqa: F401
        from CSXCAD.Viewer.Scene import ViewItem  # noqa: F401
    except ImportError:
        Show, Viewer = _Missing('Show'), _Missing('Viewer')
