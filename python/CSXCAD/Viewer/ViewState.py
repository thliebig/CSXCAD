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

"""CSXCAD.Viewer.ViewState
View state schema: defaults, validation and JSON conversion.

The view is a flat dict. Every key maps to a setter of
:class:`CSXCAD.Viewer.Viewer` (see :data:`ACCESSORS`), :data:`KEY_HELP`
explains each key. ``view``, ``focus``, ``azimuth`` and ``elevation`` only
move the camera when the state is applied: the stored camera is ``camera``.
"""

import copy
import json
import math
import numbers

import numpy as np

VERSION = 1

VIEWS = ('+x', '-x', '+y', '-y', '+z', '-z', 'xy', 'yz', 'xz',
         'iso', 'iso_x', 'iso_y', 'iso_z')
RENDER_MODES = ('solid', 'edges', 'solid+edges')
INTERACTIVE_QUALITY = ('auto', 'full', 'fast')
GRID_QUALITY = (None, 'size', 'ratio')
DIRS = ('x', 'y', 'z')

GRID_DEFAULT = dict(
    visible=True,
    color='black',
    opacity=0.3,
    # at the lowest lines the planes stay behind the structure in the iso views
    planes={d: dict(visible=True, index=0, position=None) for d in DIRS},
    outline=False,
    quality=None,
    quality_threshold=1.5,
)

#: Defaults of all state keys, in the order SetState applies them.
DEFAULTS = dict(
    version=VERSION,
    # the render area: 0.454 of the screen diagonal, aspect 4:3 (800 x 600
    # on the reference screen, e.g. offscreen)
    size=(0.454, 1.333),
    window_position=None,
    window_mode='tabs',
    background='white',
    arc_resolution=32,
    disc_material=True,
    render_mode='solid',
    transparency=None,
    edge_color=None,
    edge_angle=30.0,
    antialias=True,
    max_peels=100,
    interactive_quality='auto',
    axes=True,
    labels=False,
    grid=GRID_DEFAULT,
    clip=None,
    isolate=None,
    highlight=None,
    visible={},
    items={},
    legends={},
    view=None,
    focus=None,
    azimuth=None,
    elevation=None,
    mode_2d=False,
    camera=None,
    animation=dict(step=0, fps=20, playing=False),
)

#: state key -> (setter, getter) method names of Viewer
ACCESSORS = {
    'size': ('SetSize', 'GetViewSize'),
    'window_position': ('SetWindowPosition', 'GetWindowPosition'),
    'window_mode': ('SetWindowMode', 'GetWindowMode'),
    'background': ('SetBackground', 'GetBackground'),
    'arc_resolution': ('SetArcResolution', 'GetArcResolution'),
    'disc_material': ('SetDiscMaterial', 'GetDiscMaterial'),
    'render_mode': ('SetRenderMode', 'GetRenderMode'),
    'transparency': ('SetTransparency', 'GetTransparency'),
    'edge_color': ('SetEdgeColor', 'GetEdgeColor'),
    'edge_angle': ('SetEdgeAngle', 'GetEdgeAngle'),
    'antialias': ('SetAntialias', 'GetAntialias'),
    'max_peels': ('SetMaxPeels', 'GetMaxPeels'),
    'interactive_quality': ('SetInteractiveQuality', 'GetInteractiveQuality'),
    'axes': ('SetAxes', 'GetAxes'),
    'labels': ('SetLabels', 'GetLabels'),
    'grid': ('SetGrid', 'GetGrid'),
    'clip': ('SetClip', 'GetClip'),
    'isolate': ('Isolate', 'GetIsolate'),
    'highlight': ('Highlight', 'GetHighlight'),
    'visible': (None, None),   # SetVisible(path, bool) per entry
    'items': (None, None),     # SetItemParameter(path, name, value) per entry
    'legends': ('SetLegendPositions', 'GetLegendPositions'),
    'view': ('SetView', None),          # view, focus, azimuth, elevation: see CAMERA_STEPS
    'focus': ('Focus', None),
    'azimuth': ('Azimuth', None),
    'elevation': ('Elevation', None),
    'mode_2d': ('SetMode2D', 'GetMode2D'),
    'camera': ('SetCamera', 'GetCamera'),
    'animation': ('SetAnimation', 'GetAnimation'),
}


#: keys that only move the camera when applied, in this order: the view
#: direction, the turns, then a fit on `focus` (or on everything)
CAMERA_STEPS = ('view', 'azimuth', 'elevation', 'focus')

#: one line per key, for ``csxcad-view --list-view-keys``
KEY_HELP = {
    'version': 'format version of the view state (1)',
    'size': 'render size: [fraction, aspect] of the screen diagonal, e.g. [0.454, 1.333], '
            'or [width, height] in pixels',
    'window_position': '[x, y] of the window\'s top-left corner in fractions of the screen; null: the window system',
    'window_mode': 'GUI: "tabs" or "windows" for the 3D view and the figures',
    'background': 'a colour ("white", "#rrggbb", [r, g, b] in 0..1, or 0..255 if all are whole numbers); '
                  'two colours: a vertical gradient, bottom first',
    'arc_resolution': 'segments of a full circle',
    'disc_material': 'show the surface model of discrete materials',
    'render_mode': '"solid", "edges" or "solid+edges", for properties without a render mode of their own',
    'transparency': 'see-through: cap the opacity of all properties at 0..1; null: off',
    'edge_color': 'one edge colour for all properties; null: their own',
    'edge_angle': 'feature angle in degrees above which an edge is drawn',
    'antialias': 'FXAA anti-aliasing',
    'max_peels': 'cap of the depth-peeling passes for transparency',
    'interactive_quality': '"auto", "full" or "fast" while the view moves (GUI)',
    'axes': 'show the axes marker',
    'labels': 'show the property names with leaders to their properties',
    'grid': 'mesh grid, true|false or (partial dicts merge) {visible, color, opacity, outline, '
            'quality: null|"size"|"ratio", quality_threshold, planes: {"x"|"y"|"z": {visible, index or position}}}',
    'clip': 'section plane {normal: "x"|"y"|"z"|[nx, ny, nz], position, invert}, keeps the side below '
            '(invert: above); null: off',
    'isolate': 'show only these properties (a name or a list); "type:Metal" for all of a type '
               '(the types are listed by --describe); null: all',
    'highlight': 'outline a property name, [name, primitive number] (0, 1, ... as listed by --describe) '
                 'or a list of them; '
                 '{target: [...], dim_others: true} dims the rest',
    'visible': '{tree path: true|false}, e.g. {"properties/dumps": false, "grid": false}; '
               'the paths are listed by --describe',
    'items': '{item or figure path: {setting: value}}: settings of items such as field planes, '
             'and of figures (title, axis labels and ranges, curves), see Viewer.GetItemParameters()',
    'legends': '{item path: [x, y]}: colour legends moved out of the automatic layout',
    'view': 'look from "+x", "-x", "+y", "-y", "+z", "-z" ("xy" = "+z", "yz" = "+x", "xz" = "-y"), '
            '"iso" (= "iso_z"), "iso_x" or "iso_y" (the axis pointing up), fitted',
    'focus': 'fit on a property name, a list of names, [name, primitive number] or a box '
             '[xmin, xmax, ymin, ymax, zmin, zmax], after view, azimuth and elevation',
    'azimuth': 'turn the camera by this many degrees about the view up, after view',
    'elevation': 'tilt the camera by this many degrees (positive: from above), after view and azimuth',
    'mode_2d': '2D mode: the nearest axis view with parallel projection, no rotation',
    'camera': '{position, focal_point, view_up, view_angle, parallel_scale, parallel_projection}, '
              'applied after (and so instead of) view, focus, azimuth and elevation',
    'animation': '{step, fps, playing}',
}


#: the screen (pixels) a relative view size refers to without a real one,
#: e.g. offscreen
REFERENCE_SCREEN = (1920, 1080)


def IsRelativeSize(size):
    """ Whether a view size is ``(fraction, aspect)`` rather than pixels. """
    return float(size[0]) <= 1.0


def ResolveSize(size, screen=None):
    """ ResolveSize(size, screen=None)

    Pixel size ``(w, h)`` of a view size: pixels as given, or ``(fraction,
    aspect)``: a diagonal of `fraction` of the screen diagonal with width /
    height `aspect`. `screen` is the screen size in pixels, default
    :data:`REFERENCE_SCREEN`.
    """
    if not IsRelativeSize(size):
        return int(round(size[0])), int(round(size[1]))
    frac, aspect = float(size[0]), float(size[1])
    h = frac * math.hypot(*(screen or REFERENCE_SCREEN)) / math.hypot(aspect, 1.0)
    return max(1, int(round(aspect * h))), max(1, int(round(h)))


def RelativeSize(pixels, screen):
    """ The ``(fraction, aspect)`` of a pixel size on `screen`. """
    w, h = pixels
    return round(math.hypot(w, h) / math.hypot(*screen), 3), round(w / max(h, 1), 3)


def CheckKeys(state):
    """ Raise ``ValueError`` naming the first unknown key. """
    for key in state:
        if key not in DEFAULTS:
            raise ValueError('unknown view state key "{}" (valid keys: {})'.format(
                key, ', '.join(k for k in DEFAULTS)))
    if 'version' in state and state['version'] != VERSION:
        raise ValueError('unsupported view state version {}, expected {}'.format(state['version'], VERSION))


def _Pair(val):
    return (isinstance(val, (list, tuple)) and len(val) == 2
            and all(isinstance(v, numbers.Real) and not isinstance(v, bool) for v in val))


def CheckForms(state):
    """ Raise ``ValueError`` naming the expected form (see :data:`KEY_HELP`)
    for a view state value of the wrong type, before anything is applied:
    the containers, the switches in ``visible``, the pairs and numbers.
    The setters check the values themselves. """
    def bad(key):
        raise ValueError('invalid {} {}: {}'.format(key, json.dumps(ToJSON(state[key]), default=repr),
                                                     KEY_HELP[key]))
    for key, val in state.items():
        if key in ('visible', 'items', 'legends'):
            if val is not None and not isinstance(val, dict):
                bad(key)
            for v in (val or {}).values():
                if key == 'items' and not isinstance(v, dict):
                    bad(key)
                if key == 'legends' and v is not None and not _Pair(v):
                    bad(key)
            if key == 'visible':
                for path, v in (val or {}).items():
                    ParseBool('visible ' + str(path), v)
        elif key in ('animation', 'camera', 'clip'):
            if not (isinstance(val, dict) or (val is None and key != 'animation')):
                bad(key)
        elif key == 'grid':
            if not (val is None or isinstance(val, (bool, np.bool_, dict))):
                bad(key)
        elif key == 'size':
            if not _Pair(val) or min(val) <= 0:
                bad(key)
        elif key == 'window_position':
            if val is not None and not _Pair(val):
                bad(key)
        elif key in ('transparency', 'edge_angle', 'arc_resolution', 'max_peels'):
            if not ((val is None and key == 'transparency')
                    or (isinstance(val, numbers.Real) and not isinstance(val, bool) and math.isfinite(val))):
                bad(key)
        elif key == 'highlight':
            if not (val is None or isinstance(val, (str, list, tuple, dict))):
                bad(key)


def ParseColor(color):
    """ ParseColor(color)

    Convert a colour into an RGB tuple of floats in 0..1, plus alpha.

    Parameters
    ----------
    color : str or sequence
        A colour name, ``'#rrggbb'``, or an RGB(A) tuple, either in 0..255
        (if any value is above 1 or all are integers) or as floats in 0..1.

    Returns
    -------
    rgb : tuple of 3 float
    alpha : float or None
        None if no alpha was given.
    """
    invalid = ValueError('invalid colour {!r}: a colour name ("red"), "#rrggbb" or [r, g, b] '
                         '(0..1 or 0..255)'.format(color))
    if isinstance(color, str):
        from matplotlib import colors
        try:
            rgba = colors.to_rgba(color)
        except ValueError:
            raise invalid from None
        has_alpha = color.startswith('#') and len(color) in (5, 9)
        return tuple(float(c) for c in rgba[:3]), (float(rgba[3]) if has_alpha else None)
    try:
        vals = [float(c) for c in color]
    except (TypeError, ValueError):
        raise invalid from None
    if len(vals) not in (3, 4):
        raise invalid
    ints = all(isinstance(c, (numbers.Integral, np.integer)) for c in color)
    if ints or any(v > 1 for v in vals):
        vals = [v / 255.0 for v in vals]
    return tuple(vals[:3]), (vals[3] if len(vals) == 4 else None)


def Luminance(rgb):
    return 0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2]


def ParseBool(name, val):
    """ ParseBool(name, val)

    A switch: True/False, 1/0 or the text "true"/"false" (any case, as
    ``--set key=False`` gives it). Anything else raises ValueError naming
    `name` and the valid values, rather than counting as True. """
    if isinstance(val, (bool, np.bool_)):
        return bool(val)
    if isinstance(val, (int, np.integer)) and val in (0, 1):
        return bool(val)
    if isinstance(val, float) and val in (0.0, 1.0):
        return bool(val)
    if isinstance(val, str) and val.strip().lower() in ('true', 'false', '1', '0'):
        return val.strip().lower() in ('true', '1')
    raise ValueError('invalid {} {!r}: true or false'.format(name, val))


def ToJSON(obj):
    """ Convert tuples, numpy scalars and arrays into plain JSON types. """
    if isinstance(obj, dict):
        return {str(k): ToJSON(v) for k, v in obj.items()}
    if isinstance(obj, (list, tuple)):
        return [ToJSON(v) for v in obj]
    if isinstance(obj, np.ndarray):
        return ToJSON(obj.tolist())
    if isinstance(obj, np.bool_):
        return bool(obj)
    if isinstance(obj, np.integer):
        return int(obj)
    if isinstance(obj, (float, np.floating)):
        # NaN and inf are not JSON (nor Python literals in a view snippet)
        return float(obj) if math.isfinite(obj) else None
    return obj


def Dumps(state, indent=2):
    return json.dumps(ToJSON(state), indent=indent)


def _Number(name, val, kind=float, none=False):
    """ `val` as a finite number of `kind`, or None if `none` allows it. """
    if val is None and none:
        return None
    try:
        if isinstance(val, (bool, np.bool_)) or isinstance(val, str):
            raise TypeError
        num = kind(val)
        if kind is int and num != val:
            raise ValueError
        if not math.isfinite(num):
            raise ValueError
        return num
    except (TypeError, ValueError):
        raise ValueError('invalid {} {!r}: {}{}'.format(
            name, val, 'a whole number' if kind is int else 'a number', ' or null' if none else '')) from None


def MergeGrid(current, update):
    """ Merge a partial grid dict into a full one, validating it. """
    grid = copy.deepcopy(current)
    if not isinstance(update, dict):
        raise ValueError('invalid grid {!r}: {}'.format(update, KEY_HELP['grid']))
    for key, val in update.items():
        if key not in GRID_DEFAULT:
            raise ValueError('unknown grid key "{}" (valid keys: {})'.format(key, ', '.join(GRID_DEFAULT)))
        if key == 'planes':
            if not isinstance(val, dict):
                raise ValueError('invalid grid planes {!r}: {{"x"|"y"|"z": {{visible, index or position}}}}'
                                 .format(val))
            for d, pv in val.items():
                if d not in DIRS:
                    d = {0: 'x', 1: 'y', 2: 'z'}.get(d, d)
                if d not in DIRS:
                    raise ValueError('invalid grid plane "{}", use one of x, y, z'.format(d))
                if isinstance(pv, (bool, np.bool_)):
                    pv = dict(visible=pv)
                if not isinstance(pv, dict):
                    raise ValueError('invalid grid plane {} {!r}: true|false or {{visible, index or position}}'
                                     .format(d, pv))
                pv = dict(pv)
                for k in pv:
                    if k not in ('visible', 'index', 'position'):
                        raise ValueError('unknown grid plane key "{}" (valid keys: visible, index, position)'
                                         .format(k))
                if 'visible' in pv:
                    pv['visible'] = ParseBool('grid plane visible', pv['visible'])
                if 'index' in pv:
                    pv['index'] = _Number('grid plane index', pv['index'], int, none=True)
                if 'position' in pv:
                    pv['position'] = _Number('grid plane position', pv['position'], none=True)
                plane = grid['planes'][d]
                if pv.get('index') is not None:
                    plane['position'] = None
                if pv.get('position') is not None:
                    plane['index'] = None
                plane.update(pv)
        elif key == 'quality':
            if val not in GRID_QUALITY:
                raise ValueError('invalid grid quality "{}", use None, "size" or "ratio"'.format(val))
            grid[key] = val
        elif key == 'opacity':
            grid[key] = float(np.clip(_Number('grid opacity', val), 0, 1))
        elif key == 'quality_threshold':
            grid[key] = _Number('grid quality_threshold', val)
        elif key in ('visible', 'outline'):
            grid[key] = ParseBool('grid ' + key, val)
        elif key == 'color':
            ParseColor(val)
            grid[key] = val
        else:
            grid[key] = val
    return grid
