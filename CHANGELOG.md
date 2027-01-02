# Changelog

All notable changes to `sdl3-python` are documented in this file.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [2027a1] - Unreleased

### Added
- `sdl3.ui` native file dialogs (`open_file_dialog`, `save_file_dialog`, `open_folder_dialog` and awaitable `*_async` variants) (#50).
- `sdl3.ui` system tray: `Tray`, `TrayMenu` and `TrayEntry` (#51).
- `sdl3.Palette`, `Surface.palette`, `Surface.convert`, `get_pixel_format_details`, `get_pixel_format_name` and more `PIXELFORMAT_*` constants (#52).
- `sdl3.get_revision` and Android helpers in `sdl3.system` (#53).
- Optional `sdl3.sound` (`-DPYSDL3_WITH_SOUND=ON`, off by default): decodes WAV, AIFF, AU, VOC, FLAC, Ogg Vorbis, MP3 and tracker modules to PCM (#54).
- Optional `sdl3.gfx` (`-DPYSDL3_WITH_GFX=ON`, off by default, on the community port SDL3_gfx): shapes, polygons, Bezier curves, thick and antialiased lines, `rotozoom` and `FPSManager` (#55).
- `sdl3.rect.Color`, `FColor` and `Vertex`; geometry and color arguments accept objects, tuples, lists and dicts, including `fill_rect(rect)`, `draw_point(point)`, `draw_line(start, end)` and `clear(color)` (#56).
- `sdl3.image`: `load_bytes`, `load_io`, `load_texture_bytes`, `load_texture_io`, `load_animation`, `save_jpg`, `save_webp` (#57).
- `sdl3.ttf`: solid, shaded, blended and LCD modes, wrapped text, background color, `Font.from_bytes` / `from_io`, metrics, outline, kerning and hinting (#58).
- `sdl3.input`: pressed/held/released keyboard and mouse helper; `Event.xrel`, `yrel` and `repeat` (#59).
- `sdl3.timer.Clock` (alias `FPSManager`) (#60).
- `sdl3.net`: `wait_any`, `pending_writes`, `wait_drained`, local addresses, version, address comparison and packet loss simulation (#61).
- `Texture` properties, `update` and `lock`; `Renderer.draw_texture_rotated`; `SCALEMODE_*` and `FLIP_*` constants (#62).

### Changed
- `Renderer.viewport`, `clip_rect`, `draw_color`, `scale`, `Window.position` and the display bounds return tuple subclasses with named fields; they still compare equal to tuples (#56).
- A `gpu.ColorTargetInfo.clear_color` of the wrong length raises `ValueError` instead of `TypeError`, and alpha is optional (#56).
- `image.load_texture` with a non-`Renderer` raises `TypeError`, and `image.save_png` on a closed `Surface` raises `ValueError` (#63).
- Loading an image whose codec is not built raises `SdlError` naming the build option (#57).
- `ui.tray_supported()` returns `False` with the dummy video driver.
- The event functions and `app.run` run dialog and tray callbacks, and raise `SdlError` if a dialog failed.

### Fixed
- `quit()` now closes open fonts instead of leaking them.
- Corrupt GIF files no longer crash the interpreter in the `sdl3.image` loaders.

## [2027a0] - 2027-01-01

### Added
- NumPy interoperability without a dependency: `Surface` supports the buffer protocol and `__array_interface__`, and gains a constructor, `from_buffer`, `from_array` and `update`; `PIXELFORMAT_RGB24`; `numpy` extra (#47).
- Errors: `SdlMemoryError` (also a `MemoryError`), `set_error`, `clear_error`, `check_error`, `error_scope` and `SdlError.from_sdl` (#48).
- Video: display enumeration and modes (`get_displays`, `DisplayMode`, ...), new `Window` properties (size limits, opacity, fullscreen, borders, grabs) and `Window.set_icon` (#39).
- Render: `Renderer` blend mode, clip, viewport, scale, logical presentation, vsync and render-target properties; `create_texture`, point/line drawing and `draw_geometry` (#42).
- Events: window, wheel, text, drop, touch and pen payloads; synthetic `Event(...)`, `push_event`, `peek_events`, `has_event`, `flush_event(s)`, event filter and watchers (#40).
- Keyboard: `SCANCODE_*` and `KMOD_*` constants, modifier state, name/code conversion and text input helpers (#38).
- Audio: device listing, recording devices and `AudioStream` (#44).
- Joystick and gamepad: rumble, LED, hats, balls, GUID, power and connection state, gamepad mappings (#46).
- `sdl3.gpu`: command buffers, render/compute/copy passes, pipelines, buffers, textures, samplers and fences (#41).
- Opt-in `PYSDL3_IMAGE_*`, `PYSDL3_MIXER_*` and `PYSDL3_TTF_*` codec CMake options, all `OFF` by default (#43).
- Build instructions for the optional `sdl3.shadercross` module (#45).

### Changed
- SDL out-of-memory failures raise `SdlMemoryError`.
- `Surface()` now needs `width` and `height` (it used to return a closed surface).
- `Storage.write_file` accepts any bytes-like object, not only read-only ones.
- `wait_event` releases the GIL and checks for signals.
- Inside the `app.run` event callback, pump, poll and wait no longer pump.
- A second `Renderer.__init__`, or drawing another renderer's texture, raises `ValueError`.
- A wrong window type in `gpu.Device.claim_window`, `release_window` or `swapchain_format` raises `TypeError` (was `ValueError`).
- `quit()` now destroys GPU devices, and `quit_subsystem(INIT_VIDEO)` does not stop video while a GPU device is open.

### Fixed
- `AsyncIO.write_async` released its data while SDL was still writing it; the queue now holds the buffer until the result is collected or the queue is closed, so resizing a `bytearray` before then raises `BufferError`.
- Editable installs (`pip install -e .`, `uv sync`) left the extension in the repository root instead of `src/sdl3`, and downloaded sources into a root `_deps/`.
- Pyodide: pressing a key in the browser raised a linking error (`emscripten_compute_dom_pk_code`).
- Pyodide: `app.run` crashed the runtime; it and message boxes now raise `NotImplementedError`.
- Pyodide: `sdl3.asyncio.load_file` and `open` failed for lack of threads.
- A failed SDL call no longer reports the message left by an earlier one, and a truncated or non-UTF-8 message no longer raises `UnicodeDecodeError`.
- A `Window` kept after `quit()` no longer reaches SDL as a dangling pointer.
- `quit_subsystem(INIT_AUDIO)` no longer leaves `AudioDevice` with a freed stream.
- `app.run()` now tears down like `quit()`: objects that outlive it are invalidated, so an old `Mixer` no longer crashes and an old `Window` cannot alias a new one.

## [2026a3] - Unreleased

### Added
- Pythonic **`sdl3.sensor`** bindings (`SensorType`, `SensorInfo`, `Sensor`, `get_ids`, `list_sensors`, `update`, `STANDARD_GRAVITY`, `EVENT_SENSOR_UPDATE`, `Event.data`) (#10).
- Pythonic **`sdl3.app`** bindings for `SDL_App*` callbacks (`AppResult`, `run`, `App`) via `SDL_EnterAppMainCallbacks` (#11).
- Complete Wave 1–5 Pythonic SDL3 3.4 subsystem bindings (#12–#31):
  - Input: `sdl3.mouse`, `sdl3.touch` (with `SDL_pen` flags/axes), `sdl3.haptic`.
  - System & UI: `sdl3.timer` (with `SDL_time`), `sdl3.system` (clipboard, hints, log, power, locale, cpuinfo, misc), `sdl3.ui` (messagebox, tray/dialog guards).
  - I/O & Storage: `sdl3.properties`, `sdl3.filesystem`, `sdl3.storage`, `sdl3.process`.
  - Media & Graphics: `sdl3.rect`, `sdl3.blendmode`, `sdl3.camera`, `sdl3.vulkan`, `sdl3.metal`, `sdl3.gl`.
  - Low-level & Sync: `sdl3.guid`, `sdl3.hidapi`, `sdl3.loadso`, `sdl3.thread` (`Mutex`, `AtomicInt`, thread priority).
- Experimental **Pyodide / WebAssembly** support targeting Python 3.10+ (`build-pyodide` job in `.github/workflows/publish.yml`, `examples/web/pyodide_demo.html` running fullscreen Pong, Emscripten Python >= 3.10 check in `CMakeLists.txt`, and single-threaded `PYSDL3_LOCK` guard in `src/native/common.h`) (#3).
- `PYSDL3_SHARED_SDL` CMake option (default `OFF`) allowing SDL3 and satellite libraries to be built and installed as shared libraries inside `sdl3/` when desired (#9).
- Windows wheel DLL audit step (`delvewheel show` and wheel `.dll`/`.pyd` listing) plus `pytest` smoke test execution in `.github/workflows/publish.yml` (#9).
- Portable module-by-module smoke test suite (`tests/test_modules_smoke.py`) covering core, video, render, events, keyboard, audio, joystick/gamepad, `iostream`, `asyncio`, `image`, `ttf`, `mixer`, `net`, `gpu`, and optional `shadercross`.

### Changed
- Bumped package and Sphinx documentation version to `2026a3`.
- Updated `docs/install.rst` to reference `scikit-build-core` (replacing stale `setuptools` wording), document `PYSDL3_SHARED_SDL`, and add Pyodide / WebAssembly build instructions.
- Switched `.github/workflows/tests.yml` (Linux-only unit tests) to `pytest -v` for explicit per-module reporting.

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
