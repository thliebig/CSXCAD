# CSXCAD

Python interface of **CSXCAD**, a C++ library for describing geometry and
the physical properties attached to it, serialized as XML. It is the
geometry and material description of the
[openEMS](https://openems.de) FDTD electromagnetic field solver, and usable
on its own.

```bash
pip install CSXCAD
```

```python
from CSXCAD import ContinuousStructure

csx = ContinuousStructure()
metal = csx.AddMetal('plate')
metal.AddBox(start=[0, 0, 0], stop=[10, 20, 0])
csx.Write2XML('plate.xml')
```

The wheels carry the CSXCAD library itself, so nothing else needs to be
installed. Colour names such as `'red'` in `SetColor()` need matplotlib;
hex colours such as `'#ff0000'` work without it.

- Documentation: https://docs.openems.de
- Source and issues: https://github.com/thliebig/CSXCAD
- To build the Python interface against a CSXCAD library you installed
  yourself (e.g. together with openEMS from source), see
  https://docs.openems.de/en/stable/install/index.html
