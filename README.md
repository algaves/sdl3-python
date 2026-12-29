# py-sdl3

Python bindings for SDL3 3.4 (`import sdl3`), backed by a C extension `sdl3._sdl3`.

## Install

```sh
pip install -e .
```

Python headers are auto-fetched from python.org if the running interpreter lacks `Python.h`
(the generated `pyconfig.h` is reused), and SDL3 3.4.22 is downloaded and built statically
via CMake. A C compiler and CMake 3.16+ are required.

## Development

```sh
ruff check .
mypy
pytest
make -C docs html   # with the venv active, so sphinx-build is on PATH
```

## Python version support

`requires-python` is `>=3.8`. Verified by running the suite on CPython 3.9.25 and
3.14.10; the extension also compiles clean against the 3.8 headers, but 3.8 has not
been *run* here (no musl 3.8 build exists). Note 3.8 and 3.9 are end-of-life upstream.

Wheels built on musl are musl-specific and will not load on glibc systems.

