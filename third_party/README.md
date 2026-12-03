# Third-party sources

Used only by the self-contained build of the Python package (the
`pyproject.toml` in the repository root, i.e. the wheels and the source
package on PyPI), which sets the CMake option `CSXCAD_BUNDLED`. The usual
build (`cmake` in the repository root, `python/pyproject.toml`) uses the
installed fparser and TinyXML instead and ignores this directory.

Both libraries are frozen upstream. They are built as shared libraries named
`csxcad_fparser` and `csxcad_tinyxml`, so they cannot be mistaken for another
copy loaded in the same process.

## fparser

Function parser for C++ 4.5.1 by Juha Nieminen and Joel Yliluoma, LGPLv3
(`fparser/lgpl.txt`, which refers to `fparser/gpl.txt`). Copied unchanged
from https://github.com/thliebig/fparser at commit 4b9c845 — only the files
the library is built from, plus the licence texts.

## TinyXML

TinyXML 2.6.2 by Lee Thomason, zlib licence (`tinyxml/LICENSE.txt`, also at
the top of `tinyxml.h`), from
https://sourceforge.net/projects/tinyxml/files/tinyxml/2.6.2/tinyxml_2_6_2.tar.gz.
**Altered:** the four patches that `scripts/build_tinyxml.sh` of the
openEMS-Project applies, taken from Alpine Linux (aports commit
b1ff376e83eb49c0127b039b3684eccdf9a60694, `community/tinyxml/`):

- `tinyxml-2.6.2-defineSTL.patch` — defines `TIXML_USE_STL` in `tinyxml.h`
- `tinyxml-2.6.1-entity.patch` — encoding of elements with special characters
- `CVE-2021-42260.patch`, `CVE-2023-34194.patch` — security fixes

Only `tinyxml.cpp`, `tinyxml.h`, `tinyxmlerror.cpp` and `tinyxmlparser.cpp`
are kept: with `TIXML_USE_STL` the `tinystr` string class is not used.

## HDF5 and zlib

Not copied here: the wheel CI builds them from pinned release archives
(`.github/scripts/build_wheel_deps.py`) and links them statically.
`licenses/` holds their licence texts for the wheels, from HDF5 2.2.0 and
zlib 1.3.2; bump them together with the versions in that script.
