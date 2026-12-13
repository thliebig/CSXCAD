# -*- coding: utf-8 -*-
#
# Copyright (C) 2015,2016 Thorsten Liebig (Thorsten.Liebig@gmx.de)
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
#

"""
Mesh line smoothing: :func:`SmoothMeshLines` fills in lines between fixed
ones, so that no cell is too large and cell sizes change gradually.
"""

import numpy as np

def MeshLinesSymmetric(l, rel_tol=1e-6):
    """
    Internal function, do not use.
    """
    l = np.array(l)
    N = len(l)
    rng = l[-1]-l[0]
    if N%2==0: # even
        mid_val = 0.5*(l[0] + l[-1])
    else:      # off
        mid_val = l[(N-1)//2]

    for n in range(int(N/2)):
        if np.abs(mid_val - np.sum((l[n], l[N-n-1])))>rng*rel_tol:
            return False

    return True

def Unique(l, tol=1e-7):
    """
    Internal function, do not use.
    """
    l = np.unique(l)
    dl = np.diff(l)
    idx = np.where(dl<np.mean(dl)*tol)[0]
    if len(idx)>0:
        l = np.delete(l, idx)

    return l

def SmoothRange(start, stop, start_res, stop_res, max_res, ratio):
    """
    Internal function, do not use.
    """
    rng = (stop-start)

    # very small range
    if rng<max_res and rng<start_res*ratio and rng<stop_res*ratio:
        return Unique([start, stop])

    # very large range and easy start/stop res
    if start_res>=(max_res/ratio) and stop_res>=(max_res/ratio):
        N = np.ceil(rng / (max_res * (1 + 1e-10))).astype('int')
        tmp = np.linspace(start, stop, N+1)
        return np.append(np.append(start, tmp[1:-1]), stop)

    def one_side_taper(start_res, ratio, max_res):
        res = start_res
        pos = 0
        N = 0
        while res<max_res and pos<rng:
            res *= ratio
            pos += res
            N += 1
        if pos>rng:
            l = np.zeros(N+1)
            for n in range(N+1):
                l[n] = np.sum(start_res * ratio ** np.arange(1,n+1))
            return l * rng/pos

        _ratio = np.e**((np.log(max_res) - np.log(start_res))/(N))

        l = [0]
        pos = 0
        res = start_res
        for n in range(N):
            res *= _ratio
            pos += res
            l.append(pos)

        while pos<rng:
            pos += max_res
            l.append(pos)

        return np.array(l) * rng/l[-1]

    # need to taper start
    if start_res<(max_res/ratio) and stop_res>=(max_res/ratio):
        tmp = start + one_side_taper(start_res, ratio, max_res)
        return np.append(np.append(start, tmp[1:-1]), stop)

    # need to taper stop
    if start_res>=(max_res/ratio) and stop_res<(max_res/ratio):
        tmp = np.sort(stop - one_side_taper(stop_res, ratio, max_res))
        return np.append(np.append(start, tmp[1:-1]), stop)

    # test if max taper on both sides is possible
    pos1 = 0
    N1 = 0
    res = start_res
    while res<max_res:
        res *= ratio
        pos1 += res
        N1 += 1
    ratio1 = np.e**((np.log(max_res) - np.log(start_res))/(N1))
    pos1 = np.sum(start_res * ratio1 ** np.arange(1,N1+1))

    pos2 = 0
    N2 = 0
    res = stop_res
    while res<max_res:
        res *= ratio
        pos2 += res
        N2 += 1
    ratio2 = np.e**((np.log(max_res) - np.log(stop_res))/(N2))
    pos2 = np.sum(stop_res * ratio2 ** np.arange(1,N2+1))

    if (pos1+pos2)<rng:
        l = [0]
        for n in range(1,N1+1):
            l.append(l[-1]+start_res*ratio1**n)
        r = [0]
        for n in range(1,N2+1):
            r.append(r[-1]+stop_res*ratio2**n)

        left = rng-pos1-pos2
        N = int(np.ceil(left/max_res))

        for n in range(N):
            l.append(l[-1]+max_res)

        length = l[-1]+r[-1]
        c = Unique(np.r_[np.array(l), length-np.array(r)])
        tmp = start + c *rng/length
        return np.append(np.append(start, tmp[1:-1]), stop)

    l = [0]
    r = [0]
    while l[-1]+r[-1]<rng:
        if start_res==stop_res:
            start_res *= ratio
            l.append(l[-1]+start_res)
            stop_res  *= ratio
            r.append(r[-1]+start_res)
        elif start_res<stop_res:
            start_res *= ratio
            l.append(l[-1]+start_res)
        else:
            stop_res  *= ratio
            r.append(r[-1]+start_res)

    length = l[-1]+r[-1]
    c = Unique(np.r_[np.array(l), length-np.array(r)])
    tmp = start + c *rng/length
    return np.append(np.append(start, tmp[1:-1]), stop)

def CheckSymmetry(lines: 'Lines') -> int:
    """
    Check whether sorted lines are symmetric about their centre.

    Parameters
    ----------
    lines : sequence of floats
        The lines, sorted.

    Returns
    -------
    int
        0 if not symmetric (also for two lines or fewer), 1 if symmetric
        with a line at the centre (an odd number of lines), 2 if symmetric
        without one (an even number).

    Examples
    --------
    >>> from CSXCAD.SmoothMeshLines import CheckSymmetry
    >>> CheckSymmetry([-2, -1, 0, 1, 2]), CheckSymmetry([-2, -1, 1, 2]), CheckSymmetry([0, 1, 3])
    (1, 2, 0)
    """
    tolerance = 1e-10
    NP = len(lines)
    if NP<=2:
        return 0
    line_range = lines[-1]-lines[0]
    center = 0.5*(lines[-1]+lines[0])

    # check all lines for symmetry
    for n in range(int(NP/2)):
        if (abs((center-lines[n])-(lines[-n-1]-center)) > line_range*tolerance):
            return 0

    # check central point to be symmetry-center
    if NP%2==1:
        if (abs(lines[int(NP/2)]-center) > line_range*tolerance):
            return 0

    # if all checks pass, return true
    return 2 if NP%2==0 else 1

def SnapToLines(lines, ref, tol=1e-10):
    """
    Internal function, do not use.

    Snap every value in ``lines`` that lies within ``tol`` (relative to the
    total range of ``ref``) of a value in ``ref`` back onto that exact reference
    value. Used to preserve user-supplied fixed mesh lines bit-exactly through
    the mirrored (symmetric) smoothing paths, which otherwise reconstruct them
    from a floating-point center and introduce a ~1 ULP error.
    """
    lines = np.array(lines, dtype=float)
    ref = np.asarray(ref, dtype=float)
    if len(ref)<2:
        return lines
    abs_tol = (ref[-1]-ref[0])*tol
    # nearest reference line for each input line
    idx = np.clip(np.searchsorted(ref, lines), 1, len(ref)-1)
    left  = ref[idx-1]
    right = ref[idx]
    nearest = np.where(lines-left <= right-lines, left, right)
    snap = np.abs(lines-nearest) <= abs_tol
    lines[snap] = nearest[snap]
    return lines

def SmoothMeshLines(lines: 'Lines', max_res: float, ratio: float = 1.5, check_symmetry: bool = True) -> 'npt.NDArray[np.float64]':
    """
    Fill in mesh lines so that no cell is larger than `max_res` and
    neighbouring cells grow or shrink by at most `ratio`.

    The given lines stay where they are; the new ones go between them.

    Parameters
    ----------
    lines : sequence of floats
        The fixed lines, in any order, in drawing units.
    max_res : float
        The largest cell, in drawing units.
    ratio : float
        The largest size ratio of neighbouring cells.
    check_symmetry : bool
        Detect a symmetric set of lines and smooth one half, mirrored, so
        the result stays symmetric. False smooths the full set as is, e.g.
        for lines that are symmetric only by chance.

    Returns
    -------
    numpy.ndarray
        The lines, sorted and unique.

    Raises
    ------
    ValueError
        If `ratio` is not larger than 1.

    Examples
    --------
    >>> from CSXCAD.SmoothMeshLines import SmoothMeshLines
    >>> SmoothMeshLines([0, 10], 2.5).tolist()
    [0.0, 2.5, 5.0, 7.5, 10.0]
    """
    if not ratio > 1:
        raise ValueError('ratio must be larger than 1, got %r' % (ratio,))
    out_l = Unique(lines)
    orig_l = out_l
    sym = CheckSymmetry(out_l) if check_symmetry else 0
    if sym==1:
        center = 0.5*(out_l[-1]+out_l[0])
        out_l = out_l[:int(len(out_l)/2)+1]
    elif sym==2:
        center = 0.5*(out_l[-1]+out_l[0])
        out_l = out_l[:int(len(out_l)/2)]

    dl = np.diff(out_l)

    tol_res = max_res * (1 + 1e-10)
    while np.any(dl > tol_res):
        N = len(out_l)
        dl[dl <= tol_res] = np.max(dl)*2
        idx = np.argmin(dl)
        dl = np.diff(out_l)
        if idx>0:
            start_res = dl[idx-1]
        else:
            start_res = max_res
        if idx<len(dl)-1:
            stop_res = dl[idx+1]
        else:
            stop_res = max_res
        l = SmoothRange(out_l[idx], out_l[idx+1], start_res, stop_res, max_res, ratio)
        out_l = Unique(np.r_[out_l, l])
        dl = np.diff(out_l)

        if len(out_l)==N:
            break

    if sym==1:
        return SnapToLines(Unique(np.r_[out_l, 2*center-out_l[:-1]]), orig_l)
    elif sym==2:
        l = SmoothRange(out_l[-1], 2*center-out_l[-1], dl[-1], dl[-1], max_res, ratio)
        return SnapToLines(Unique(np.r_[out_l, l, 2*center-out_l]), orig_l)
    return Unique(out_l)


if __name__ == "__main__":

    import pylab as plt
#    print(SmoothRange(0., 1., 10., 50., 25., 1.5))
#    print(SmoothRange(0., 100., 1., 50., 25., 1.5))
#    print(SmoothRange(0., 100., 50., 1., 25., 1.5))
#    print(SmoothRange(0., 135., 5., 1.5, 25., 1.5))
#    print(SmoothRange(0., 10., 6., 6.5, 25., 1.5))

#    l = [-100, -50,  50, 100]
#    l = [ -50., 100., 0., 0.381, 0.762, 1.143, 1.524]
#
    l = [-100, -90, 0, 90, 100]

    l = np.array([-6574.4, -6351.2, -4798.8, -4575.6, -1049.4, -826.198,  826.198, 1049.4, 4575.6, 4798.8, 6351.2, 6574.4])+6574.4
    print (l)

    print("sym: ", CheckSymmetry(l))
#    print(np.mean(l))
#
    plt.plot(l, l, 'k*')
    ol = SmoothMeshLines(l, 892.809033532)
    print(ol)
    print("sym: ", CheckSymmetry(ol))
#    ol = SmoothMeshLines(l, 800)
#    print(np.mean(ol))
#    print(ol)

    plt.plot(ol, ol, 'r*')
    plt.show()
