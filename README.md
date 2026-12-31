# sdl3-python

![PyPI - Version](https://img.shields.io/pypi/v/sdl3-python?style=flat-square)
![Python - Version](https://img.shields.io/badge/python-%3E%3D3.8-brightgreen?style=flat-square)
![PyPI - Wheel](https://img.shields.io/pypi/wheel/sdl3-python?style=flat-square)
![PyPI - Downloads](https://img.shields.io/pepy/dt/sdl3-python?style=flat-square)
![Docs](https://img.shields.io/badge/docs-sphinx-blue?style=flat-square)
![License](https://img.shields.io/badge/license-Zlib-green?style=flat-square)

Python bindings for SDL3 3.4 (`import sdl3`). The compiled native code is the `sdl3` package initializer itself; there is no separately importable C extension module.

## Install

```sh
pip install -e .
```

Python headers are auto-fetched from python.org if the running interpreter lacks `Python.h`
(the generated `pyconfig.h` is reused), and SDL3 3.4.22 is downloaded and built statically
via CMake together with the default satellite libraries. A C compiler, CMake 3.16+, and
development packages for libpng and FreeType are required.

## Modules

One native package initializer powers the core API and these optional Python
submodules (built by default unless noted):

| Module | What it provides | Build |
|---|---|---|
| `sdl3` | windows, renderer, surfaces/textures, events, audio, input | built-in |
| `sdl3.image` | image loading (PNG, JPEG, SVG, GIF) and PNG saving | `PYSDL3_WITH_IMAGE=ON` |
| `sdl3.ttf` | `Font` loading, measurement, styling, text rendering | `PYSDL3_WITH_TTF=ON` |
| `sdl3.mixer` | `Mixer`, `Audio` clips, `Track` playback/pause/fade/gain | `PYSDL3_WITH_MIXER=ON` |
| `sdl3.net` | TCP `Server`/`Stream`, UDP `DatagramSocket`, hostname resolution | `PYSDL3_WITH_NET=ON` |
| `sdl3.gpu` | `Device`, `Shader`, driver and capability queries | built-in (bindings) |
| `sdl3.shadercross` | HLSL/SPIR-V compilation, transpilation, reflection | `PYSDL3_WITH_SHADERCROSS=ON` (default `OFF`) |

If a satellite module was not built, importing it raises a clear `ImportError`.
See `examples/` for runnable examples for every module and `examples/assets/CREDITS.md`
for asset licenses.

## Development

```sh
ruff check .
mypy
pytest
make -C docs html        # uses .venv-docs (sphinx needs Python >=3.13; project .venv is 3.8)
make -C docs livehtml    # live-reload preview at http://127.0.0.1:8000
```

Docs venv setup (once): `uv venv --python 3.15 .venv-docs && uv pip install
--python .venv-docs/bin/python -e ".[docs]"`.

## C code style

The C sources under `src/native/` are formatted with clang-format and checked
with clang-tidy; both read their configuration from `.clang-format` and
`.clang-tidy` in the repository root:

```sh
clang-format -i src/native/*.c src/native/*.h
clang-tidy -p . src/native/*.c   # -p reads build/cmake/compile_commands.json
```

CMake generates `compile_commands.json` on every configure (this repo sets
`CMAKE_EXPORT_COMPILE_COMMANDS ON`); the repo-root `compile_commands.json`
symlink lets clang-tidy and IDEs find it. Check additions or pruning are
documented in `.clang-tidy` itself; targeted exceptions use
`NOLINTNEXTLINE(...)` with a reason.

### Version/platform compatibility macros

All interpreter-version and OS differences are handled through compile-time
macros injected by CMake. The encoding is `PYSDL3_PY_VERSION = major * 100 +
minor`: Python 3.8 → 308, 3.14 → 314. Feature code checks boundaries using
`PYSDL3_PY_AT_LEAST(major, minor)` / `PYSDL3_PY_BEFORE(major, minor)` and never
reads raw `PY_VERSION_HEX`. Platform code checks exactly one `PYSDL3_OS_*`
macro (`PYSDL3_OS_WINDOWS`, `PYSDL3_OS_MACOS`, `PYSDL3_OS_EMSCRIPTEN`, or
`PYSDL3_OS_UNIX`); free-threading remains on the Python header's
`Py_GIL_DISABLED`, which is orthogonal to version and platform.

`common.h` defines the contract: when CMake does not inject the macros (IDEs,
standalone builds), it falls back to deriving them from `PY_MAJOR_VERSION` /
`PY_MINOR_VERSION`, and it raises a compile-time error if the injected value
does not match the Python headers (catches stale CMake caches). All shim logic
lives in `common.h` / `common.c` plus the `Py_mod_*` slot guards in `module.c`;
the rest of the extension targets the Python 3.8 C API baseline.

## Python version support

`requires-python` is `>=3.8` — Python 3.8 is the last CPython with official
Windows 7 support, which is why it is the floor. One code base serves every
version: interpreter-version differences in the C extension are isolated in
`src/native/common.h` / `common.c` (compat shims) and the `Py_mod_*` slot
guards in `module.c`; free-threading remains a runtime capability of
CPython 3.13+ builds only. Verified by running the suite on CPython 3.8, 3.9,
3.10, 3.12, 3.15.3 (GIL build) and CPython 3.14.7 free-threaded
(`python3.14t`, GIL disabled).

The extension declares `Py_mod_gil = Py_MOD_GIL_NOT_USED`, so importing it
under a free-threaded interpreter does not re-enable the GIL: all SDL access
and handle lifetimes are serialized by a per-module lock, and Python-side
argument parsing, object allocation, and error raising always happen outside
the lock. Subinterpreters are explicitly rejected
(`Py_mod_multiple_interpreters`) because SDL state is process-global.
`wait_event()` is the one blocking call that runs without the lock; event
polling should still happen on your main/application thread per SDL's rules.

### Windows 7

Runtime support comes from CPython 3.8 (use the 3.8.10 installer, the last
official Python release supporting Windows 7) and SDL3, which still supports
all desktop Windows versions back to XP. The bindings call no
OS-version-specific APIs. Install the package from source with a CMake 3.16+
and a C11-capable MSVC build; SDL3 is linked statically, so no extra runtime
DLLs are needed beyond CPython's own.

Wheels built on musl are musl-specific and will not load on glibc systems.

