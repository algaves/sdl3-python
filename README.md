# sdl3-python

![PyPI - Version](https://img.shields.io/pypi/v/sdl3-python?style=flat-square)
![Python - Version](https://img.shields.io/badge/python-%3E%3D3.8-brightgreen?style=flat-square)
![PyPI - Wheel](https://img.shields.io/pypi/wheel/sdl3-python?style=flat-square)
![PyPI - Downloads](https://img.shields.io/pepy/dt/sdl3-python?style=flat-square)
![Docs](https://img.shields.io/badge/docs-sphinx-blue?style=flat-square)
![License](https://img.shields.io/badge/license-Zlib-green?style=flat-square)

Python 3.8+ bindings for SDL3 3.4 (`import sdl3`).

## Install

```sh
pip install sdl3-python
```

To build from source, a C11 compiler, CMake 3.16+, and development headers for
libpng and FreeType are required. SDL3 3.4.22 and the default satellite
libraries are downloaded and built statically via CMake:

```sh
pip install -e .
```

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
            event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.SDLK_ESCAPE
        ):
            running = False

    renderer.draw_color = (30, 144, 255)
    renderer.clear()
    renderer.present()

renderer.close()
window.close()
sdl3.quit()
```

Runnable demos for every module live in `examples/`.

## Modules

| Module | Description | CMake flag |
|---|---|---|
| `sdl3` | Windows, renderer, surfaces/textures, events, audio, input | built-in |
| `sdl3.image` | Image loading (PNG, JPEG, SVG, GIF) and PNG saving | `PYSDL3_WITH_IMAGE=ON` |
| `sdl3.ttf` | TrueType fonts (`Font`) and text rendering | `PYSDL3_WITH_TTF=ON` |
| `sdl3.mixer` | Audio mixing (`Mixer`, `Audio`, `Track`) | `PYSDL3_WITH_MIXER=ON` |
| `sdl3.net` | TCP (`Server`/`Stream`), UDP (`DatagramSocket`), DNS | `PYSDL3_WITH_NET=ON` |
| `sdl3.gpu` | `Device`, `Shader`, driver/capability queries | built-in |
| `sdl3.shadercross` | HLSL/SPIR-V compilation, transpilation, reflection | `PYSDL3_WITH_SHADERCROSS=ON` (default `OFF`) |

## Development

```sh
ruff check .
mypy
pytest
make -C docs html        # build Sphinx docs (uses .venv-docs)
make -C docs livehtml    # live-reload preview at http://127.0.0.1:8000
```

See `docs/architecture.rst` and `docs/development.rst` for internals, C tooling
(`clang-format` / `clang-tidy`), compatibility macros, and free-threading
details.

## License

[Zlib](LICENSE.md)
