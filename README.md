# sdl3-python

![PyPI - Version](https://img.shields.io/pypi/v/sdl3-python?style=flat-square)
![Python - Version](https://img.shields.io/badge/python-%3E%3D3.8-brightgreen?style=flat-square)
![PyPI - Wheel](https://img.shields.io/pypi/wheel/sdl3-python?style=flat-square)
![PyPI - Downloads](https://img.shields.io/pepy/dt/sdl3-python?style=flat-square)
![Docs](https://img.shields.io/badge/docs-sphinx-blue?style=flat-square)
![License](https://img.shields.io/badge/license-Zlib-green?style=flat-square)

Modern, lightweight **Python 3.8–3.15** bindings for **SDL 3.4** — with free-threading support, `asyncio` file I/O, and static SDL3 bundling (`import sdl3`).

## Install

```sh
pip install sdl3-python
```

Precompiled wheels are published for Windows (`x86`, `AMD64`, `ARM64`) and Linux `aarch64`. On Linux `x86_64`/musl and macOS, `pip` builds cleanly from source via CMake and `scikit-build-core`.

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

Runnable demos live in [`examples/`](https://github.com/algaves/sdl3-python/tree/main/examples) and full guides are available in the [documentation](https://algaves.github.io/sdl3-python/).

## Development

```sh
pip install --no-build-isolation -e ".[dev]"
ruff check src/ tests/ examples/
mypy src/sdl3
pytest
make -C docs livehtml    # http://127.0.0.1:8000
```

## License

[Zlib](https://github.com/algaves/sdl3-python/blob/main/LICENSE.md)

---

*Development @ Algaves 2026*
