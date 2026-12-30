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
make -C docs livehtml  # live-reload preview at http://127.0.0.1:8000
```

## Python version support

`requires-python` is `>=3.10`. Verified by running the suite on CPython 3.15.3
(GIL build) and CPython 3.14.7 free-threaded (`python3.14t`, GIL disabled).

The extension declares `Py_mod_gil = Py_MOD_GIL_NOT_USED`, so importing it
under a free-threaded interpreter does not re-enable the GIL: all SDL access
and handle lifetimes are serialized by a per-module lock, and Python-side
argument parsing, object allocation, and error raising always happen outside
the lock. Subinterpreters are explicitly rejected
(`Py_mod_multiple_interpreters`) because SDL state is process-global.
`wait_event()` is the one blocking call that runs without the lock; event
polling should still happen on your main/application thread per SDL's rules.

Wheels built on musl are musl-specific and will not load on glibc systems.

