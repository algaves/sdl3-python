# Changelog

All notable changes to `sdl3-python` are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [2026a2] - 2026-12-31

### Added
- `sdl3.IOStream` (`src/native/iostream.c`) synchronous file-like wrapper with `from_file`, `from_bytes`, `read`, `readinto`, `write`, `seek`, `tell`, `flush`, `close`, and GIL release during disk I/O (#1).
- `sdl3.asyncio` (`src/native/asyncio.c`, `src/sdl3/asyncio.py`) hybrid async I/O API with `pump()` and automatic daemon-thread reaper modes (`load_file`, `open`, `AsyncIOQueue`, `AsyncFile`) (#2).
- `os.PathLike` (`pathlib.Path`) support across `sdl3.image`, `sdl3.ttf`, and `sdl3.mixer` via `PyUnicode_FSConverter` (#5).
- `sdl3.gpu.get_drivers() -> list[str]` helper (#5).
- `DatagramSocket.recv(max_bytes, timeout_ms)` matching `Stream.recv` (`receive` kept as backward-compatible alias) (#5).
- `__repr__` across core and satellite classes, plus `__eq__` and `__hash__` on `sdl3.net.Address` (#5).
- `METH_KEYWORDS` support on `init`, `init_subsystem`, `quit_subsystem`, `was_init`, `wait_event` (now defaults to `timeout_ms=-1`), `AudioDevice.queue`, `Joystick`, and `Gamepad` (#5).
- Precompiled wheel matrix entries for **Windows `AMD64` Python 3.8–3.9** (`cibuildwheel 2.23.3`) and **Linux `aarch64` Python 3.10–3.15** (`ubuntu-24.04-arm`, `manylinux_2_28`) (#4).
- `EMSCRIPTEN` CMake defaults preparing for Pyodide / WebAssembly support (Python 3.10+) (#3).
- Full inline example code embedded in `docs/examples.rst` via `.. literalinclude::` (15 examples including `async_io.py`).
- Sphinx roadmap page (`docs/roadmap.rst`).
- Rich PyPI metadata in `pyproject.toml`: `authors`/`maintainers`, `license`, `keywords`, `classifiers`, and `[project.urls]`.

### Changed
- Migrated PEP 517 build backend from `setuptools` + `setup.py` to `scikit-build-core>=0.10` (#6).
- **Breaking:** Renamed all 257 key code constants from `SDLK_*` to `K_*` (e.g., `SDLK_ESCAPE` → `K_ESCAPE`, `SDLK_LSHIFT` → `K_LSHIFT`) (#7).
- Refreshed `README.md` with a standard GitHub layout and updated `Development Status` classifier to `1 - Planning`.

### Fixed
- `src/native/shadercross.c`: replaced `"N"` with `"O"` + explicit `Py_DECREF` in `sc_reflect_graphics`, and fixed format string `"s|si|z"` → `"s|siz"`.
- `src/native/surface.c`: destroy SDL handle if wrapper allocation fails in `pysdl3_surface_wrap` / `pysdl3_texture_wrap`.
- `src/native/render.c`: removed redundant `SDL_DestroyRenderer` after parent window destruction.
- `src/native/ttf.c` and `src/native/gpu.c`: propagate `PyModule_AddObjectRef` errors.
- Stubs and docs: `SdlError(RuntimeError)`, `@overload` for `Renderer.clear`, `SDL_AUDIO_*` constants, `sdl3.image.Surface` re-export, `sdl3.ttf.Font` properties, `keyboard.c` in `docs/architecture.rst`, and `sdl3.gpu` `ImportError` message.

## [2026a1] - 2026-12-31

### Fixed
- Added `readme = "README.md"` to `pyproject.toml` so the project description renders on PyPI.

## [2026a0] - 2026-12-31

### Added
- Renamed project to `sdl3-python`.
- Categorized Sphinx documentation (modules, classes, functions, constants, tutorials, and source installation guide).
- Satellite module examples (`image`, `ttf`, `mixer`, `net`, `gpu`, `shadercross`).
- Simplified `README.md` with 6 `flat-square` badges and total downloads badge.
- Automated publishing workflow (`.github/workflows/publish.yml`) for `sdist` and precompiled Windows wheels (`x86`, `AMD64`, `ARM64`) to GitHub Releases and PyPI (Trusted Publishing / OIDC).
