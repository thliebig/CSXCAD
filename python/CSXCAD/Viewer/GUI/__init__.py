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

"""CSXCAD.Viewer.GUI
PySide6 GUI around :class:`CSXCAD.Viewer.Viewer`.

A thin wrapper: toolbars and menus are generated from the action registry
(:mod:`CSXCAD.Viewer.Actions`), and every widget calls core methods only.
"""

import sys

from CSXCAD.Viewer import _PrepareQt

_OTHER_BINDINGS = ('PyQt5', 'PyQt6', 'PySide2')
_WINDOWS = []


def CanUseGUI() -> 'tuple[bool, str | None]':
    """ CanUseGUI()

    Whether the PySide6 GUI can be used in this process.

    Returns
    -------
    ok : bool
    reason : str or None
        Why not, if worth a warning (None if PySide6 is simply missing).
    """
    for mod in _OTHER_BINDINGS:
        if mod in sys.modules:
            return False, '{} is already loaded (e.g. by matplotlib); a second Qt binding could crash'.format(mod)
    try:
        import PySide6  # noqa: F401
    except ImportError:
        return False, None
    app = _ExistingApp()
    if app is not None and app.platformName() == 'wayland':
        return False, ('the running Qt application uses Wayland, which cannot host the VTK window; '
                       'import CSXCAD.Viewer before the first matplotlib figure')
    from CSXCAD.Viewer.Core import DisplayAvailable
    if not DisplayAvailable():
        return False, 'no usable display'
    # let a later matplotlib QtAgg backend pick PySide6 too
    _PrepareQt()
    return True, None


def _ExistingApp():
    if 'PySide6.QtWidgets' not in sys.modules:
        return None
    from PySide6.QtWidgets import QApplication
    return QApplication.instance()


def GetApp():
    """ The QApplication, created if none exists (never a second one). """
    from PySide6.QtWidgets import QApplication
    app = QApplication.instance()
    if app is None:
        # VTK's Qt widget embeds a native X11 window; on a Wayland session
        # use XWayland for it
        _PrepareQt()
        app = QApplication(sys.argv[:1] or ['csxcad-view'])
        app.setApplicationName('csxcad-view')
        app.setOrganizationName('CSXCAD')
    return app


def OpenWindow(viewer):
    """ OpenWindow(viewer)

    The GUI window open on `viewer`, or None.
    """
    for win in _WINDOWS:
        if win.viewer is viewer and win.isVisible():
            return win
    return None


def ShowGUI(viewer, block=True, window_class=None):
    """ ShowGUI(viewer, block=True, window_class=None)

    Open a GUI window on `viewer`, or raise the one open on it already (e.g.
    by ``Show(block=False)``, then `window_class` does not apply). Blocking
    returns the final view state when the window is closed; otherwise
    returns at once (see :func:`Exec`). `window_class` is a
    :class:`~CSXCAD.Viewer.GUI.MainWindow.MainWindow` subclass to use
    instead.
    """
    GetApp()
    win = OpenWindow(viewer)
    if win is not None:
        win.raise_()
        win.activateWindow()
        viewer.Render()
    else:
        if window_class is None:
            from CSXCAD.Viewer.GUI.MainWindow import MainWindow as window_class
        win = window_class(viewer)
        _WINDOWS.append(win)
        win.show()
        win.Start()
    if not block:
        return None
    from PySide6.QtCore import QEventLoop
    loop = QEventLoop()
    win.closed.connect(loop.quit)
    if win.isVisible():
        _ExecInterruptible(loop, [win])
    return win.final_state


def _ExecInterruptible(loop, windows, done=None):
    """ Run `loop`; Ctrl-C in the terminal closes `windows` and then raises
    KeyboardInterrupt, as for plt.show(). A short timer lets Python see the
    signal while Qt waits, and ends the loop once `done()` is true. """
    import signal
    from PySide6.QtCore import QTimer
    interrupted = []

    def on_sigint(signum, frame):
        interrupted.append(1)
        for w in list(windows):
            w.close()
        loop.quit()
    try:
        previous = signal.signal(signal.SIGINT, on_sigint)
    except ValueError:   # not in the main thread
        previous = None
    def on_tick():
        if done is not None and done():
            loop.quit()
    tick = QTimer()
    tick.timeout.connect(on_tick)
    tick.start(200)
    try:
        loop.exec()
    finally:
        tick.stop()
        if previous is not None:
            signal.signal(signal.SIGINT, previous)
    if interrupted:
        raise KeyboardInterrupt


def ShowProgress(text: 'str | None', fraction: 'float | None' = None) -> bool:
    """ ShowProgress(text, fraction=None)

    A long computation of the script (e.g. openEMS's NF2FF) in the status
    bar of every open viewer window: `text` and a progress bar at `fraction`
    (0 to 1, None: busy); `text` None ends it. Handles the pending window
    events, so that the windows paint and stay usable while the script
    computes: call it often (e.g. every 0.1 s) from the main thread, with
    the work in another one. Returns whether a window shows it.
    """
    wins = [w for w in _WINDOWS if w.isVisible()]
    for w in wins:
        w.ShowProgress(text, fraction)
    if wins:
        from PySide6.QtWidgets import QApplication
        QApplication.processEvents()
    return bool(wins)


def Exec() -> None:
    """ Exec()

    Run the Qt event loop until the last viewer window is closed.
    """
    if not _WINDOWS:
        return
    from PySide6.QtCore import QEventLoop
    GetApp()
    loop = QEventLoop()
    # polled: also windows opened meanwhile count, and no connections pile up
    if any(w.isVisible() for w in _WINDOWS):
        _ExecInterruptible(loop, _WINDOWS, done=lambda: not any(w.isVisible() for w in _WINDOWS))


def _Forget(win):
    if win in _WINDOWS:
        _WINDOWS.remove(win)
