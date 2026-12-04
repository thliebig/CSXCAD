"""
The examples in the docstrings and on the PyPI page run as written.

CI also type checks them against the stubs:

    python3 test_examples.py --write examples.py
    mypy --strict --disable-error-code union-attr examples.py
"""

import contextlib
import doctest
import importlib
import inspect
import io
import os
import re
import shutil
import sys
import tempfile
import unittest

MODULES = ['CSXCAD', 'CSXCAD.CSXCAD', 'CSXCAD.CSProperties', 'CSXCAD.CSPrimitives',
           'CSXCAD.CSRectGrid', 'CSXCAD.CSTransform', 'CSXCAD.ParameterObjects',
           'CSXCAD.Utilities', 'CSXCAD.SmoothMeshLines']
PYPI_PAGE = os.path.join(os.path.dirname(os.path.abspath(__file__)), os.pardir, 'PYPI.md')


def docstrings():
    for name in MODULES:
        mod = importlib.import_module(name)
        yield name, mod.__doc__
        for key, obj in vars(mod).items():
            if getattr(obj, '__module__', None) != name:
                continue
            if inspect.isclass(obj):
                yield name + '.' + key, obj.__doc__
                for attr, member in vars(obj).items():
                    if callable(member) or isinstance(member, (property, staticmethod)):
                        yield name + '.' + key + '.' + attr, getattr(member, '__doc__', None)
            elif inspect.isroutine(obj):
                yield name + '.' + key, obj.__doc__


def examples():
    """ A doctest for each docstring with examples. """
    parser = doctest.DocTestParser()
    seen = set()
    for name, doc in docstrings():
        if doc and '>>>' in doc and doc not in seen:
            seen.add(doc)
            yield parser.get_doctest(doc, {}, name, None, 0)


def pypi_example():
    with open(PYPI_PAGE) as f:
        return re.search(r'```python\n(.*?)```', f.read(), re.S).group(1)


def write_examples(path):
    """ All examples as one module, each in a function, for a type checker. """
    out = ['import numpy as np', '']
    for n, test in enumerate(examples()):
        out.append('def example_{}() -> None:  # {}'.format(n, test.name))
        for ex in test.examples:
            out += ['    ' + line for line in ex.source.rstrip('\n').splitlines()]
        out.append('')
    out.append('def example_pypi() -> None:')
    out += ['    ' + line for line in pypi_example().rstrip('\n').splitlines()]
    with open(path, 'w') as f:
        f.write('\n'.join(out) + '\n')


class Test_Examples(unittest.TestCase):
    def setUp(self):
        # the examples write files
        self.cwd = os.getcwd()
        self.tmp = tempfile.mkdtemp()
        os.chdir(self.tmp)

    def tearDown(self):
        os.chdir(self.cwd)
        shutil.rmtree(self.tmp)

    def test_docstring_examples(self):
        runner = doctest.DocTestRunner(optionflags=doctest.NORMALIZE_WHITESPACE)
        report = io.StringIO()
        tests = list(examples())
        self.assertGreater(len(tests), 25)
        for test in tests:
            runner.run(test, out=report.write)
        self.assertEqual(runner.failures, 0, report.getvalue())

    def test_pypi_page_example(self):
        with contextlib.redirect_stdout(io.StringIO()):
            exec(compile(pypi_example(), PYPI_PAGE, 'exec'), {})
        self.assertTrue(os.path.isfile('microstrip.xml'))


if __name__ == '__main__':
    if sys.argv[1:2] == ['--write']:
        write_examples(sys.argv[2])
    else:
        unittest.main()
