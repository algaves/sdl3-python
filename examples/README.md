# sdl3-python examples

Run from the repository root with the project venv active (or any Python that
has sdl3-python installed, e.g. `pip install -e .`):

```console
python examples/basics/hello_world.py
python examples/games/pong.py
```

On machines without a display or audio device, set the SDL dummy drivers
explicitly (the examples no longer force them), e.g. for a headless smoke run:

```console
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 30 python examples/basics/keyboard.py
```

Interactive examples run until you quit them (Esc or the window close
button). `audio_tone.py`, `mixer_playback.py`, the `net_*` examples,
`gpu_device.py`, and `shaders.py` finish on their own. Examples that need an
optional module report a clear message and exit with status 0 when the module
is not available in the current build.

## Basics

| Example | Shows | Needs |
|---|---|---|
| `basics/hello_world.py` | minimal window + renderer loop | core |
| `basics/window_loop.py` | same loop, dummy-driver friendly | core |
| `basics/keyboard.py` | `get_keyboard_state()` polling, key events, key/scancode/mod | core |
| `basics/audio_tone.py` | `AudioDevice`: queue synthesized samples, device properties | core |
| `basics/textures.py` | `sdl3.image`: PNG/JPEG/SVG/GIF loading, Surface → Texture | `sdl3.image` |
| `basics/sprites.py` | sprite-atlas animation and movement | `sdl3.image` |
| `basics/text.py` | `sdl3.ttf`: Font properties, measure, render to texture | `sdl3.ttf` |
| `basics/mixer_playback.py` | `sdl3.mixer`: play/pause/stop/fade, gain, format switching | `sdl3.mixer` |
| `basics/net_echo_server.py` | `sdl3.net`: TCP server, accept, send/recv | `sdl3.net` |
| `basics/net_echo_client.py` | matching TCP client | `sdl3.net` |
| `basics/net_datagram.py` | UDP send/receive via `DatagramSocket` | `sdl3.net` |
| `basics/gpu_device.py` | `sdl3.gpu`: Device creation, driver/capabilities, claim_window | `sdl3.gpu` |
| `basics/shaders.py` | `sdl3.shadercross`: transpile/reflect, create GPU shader objects | `sdl3.shadercross` |

Examples that need an optional module are added together with that module and
report a clear message when it is not built on the current platform.

## Games

- `games/pong.py` — complete Pong using only the core API (rectangles plus
  synthesized beeps; no external assets). One player vs a simple AI, played to
  7 points; Space serves/pauses, R resets, Esc quits. Sound falls back
  silently when no audio device is available.

## Assets

`assets/` holds small, self-contained assets used by the module examples:
procedurally generated textures/sprites/audio (CC0 1.0), a short tone, HLSL
shader sources, and the Noto Sans Regular font (SIL OFL 1.1, license text
alongside it). Every file's source, author, license, and SHA-256 is listed in
`assets/CREDITS.md`. Nothing here is required by the core examples.
