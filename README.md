# sdl3-python

![PyPI - Version](https://img.shields.io/pypi/v/sdl3-python?style=flat-square)
![Python - Version](https://img.shields.io/badge/python-%3E%3D3.8-brightgreen?style=flat-square)
![PyPI - Wheel](https://img.shields.io/pypi/wheel/sdl3-python?style=flat-square)
![PyPI - Downloads](https://img.shields.io/pepy/dt/sdl3-python?style=flat-square)
![Docs](https://img.shields.io/badge/docs-sphinx-blue?style=flat-square)
![License](https://img.shields.io/badge/license-Zlib-green?style=flat-square)

Python 3.8–3.15 bindings for **SDL 3.4**, built as a lightweight native package (`import sdl3`) with free-threading support and `asyncio` file I/O.

## Features

- **Core SDL3:** windows, events, 2D rendering, surfaces, textures, audio, keyboard (`K_*`), joystick/gamepad, `IOStream`, and `sdl3.app` (`SDL_App*` callbacks).
- **Extended SDL3 3.4 modules:** `mouse`, `touch` (with `SDL_pen`), `sensor`, `haptic`, `timer`, `system` (clipboard, hints, log, power, locale, cpuinfo, misc), `ui`, `properties`, `filesystem`, `storage`, `process`, `rect`, `blendmode`, `camera`, `vulkan`, `metal`, `gl`, `guid`, `hidapi`, `loadso`, and `thread`.
- **Async I/O:** `sdl3.asyncio` backed by `SDL_AsyncIO` (`pump()` and automatic modes).
- **Satellite modules:** `sdl3.image`, `sdl3.ttf`, `sdl3.mixer`, `sdl3.net`, `sdl3.gpu`, and opt-in `sdl3.shadercross`, `sdl3.sound` and `sdl3.gfx`.
- **Modern Python & platforms:** type stubs (`mypy --strict`), `os.PathLike` support, optional context managers, CPython 3.13t–3.15t free-threading, plus experimental **Pyodide / WebAssembly** (Python 3.10+) and **Android** (Termux / Pydroid 3, NDK API 24+).

## Installation

```sh
pip install sdl3-python
```

Precompiled wheels are published for **Windows** (`x86` 3.8–3.15, `AMD64` 3.8–3.15, `ARM64` 3.11–3.15) and **Linux `aarch64`** (3.10–3.15), with **Pyodide `wasm32`** wheels (3.12 and 3.13) attached to GitHub Releases and **Android NDK** (`arm64-v8a` / `x86_64`) builds compiled during releases via `publish.yml`. On Linux `x86_64`/musl, macOS, and Termux, `pip` builds from source via CMake and `scikit-build-core`.

See the [installation guide](https://algaves.github.io/sdl3-python/install.html) for system dependencies and source builds.

## Quickstart

```python
import sdl3

sdl3.init()
window = sdl3.Window("Hello world from SDL3!", 640, 480, sdl3.WINDOW_RESIZABLE)
renderer = sdl3.Renderer(window)

running = True
while running:
    for event in sdl3.poll_events():
        if event.type == sdl3.EVENT_QUIT or (
            event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.K_ESCAPE
        ):
            running = False

    renderer.draw_color = (30, 144, 255)
    renderer.clear()
    renderer.present()

renderer.close()
window.close()
sdl3.quit()
```

## Documentation & Examples

- **Documentation:** https://algaves.github.io/sdl3-python/
- **Examples:** [`examples/`](https://github.com/algaves/sdl3-python/tree/main/examples) (runnable scripts for every module, plus Pong)
- **Issues & Roadmap:** [GitHub Issues](https://github.com/algaves/sdl3-python/issues) · [Roadmap](https://algaves.github.io/sdl3-python/roadmap.html)

## Development

```sh
pip install --no-build-isolation -e ".[dev]"
ruff check src/ tests/ examples/
mypy src/sdl3
pytest
make -C docs livehtml    # http://127.0.0.1:8000
```

## License

Licensed under the [Zlib License](https://github.com/algaves/sdl3-python/blob/main/LICENSE.md).

---

*Development @ Algaves 2026*
