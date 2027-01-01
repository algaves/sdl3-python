Roadmap
=======

Current version: **2026a2** (branch ``release/v2026a2``).

This page tracks SDL3 module coverage, C hardening, stubs/documentation
hygiene, and packaging improvements.

Completed (``2026a0`` – ``2026a2``)
-----------------------------------

Core & Satellites
^^^^^^^^^^^^^^^^^

* Core ``sdl3`` bindings: ``init``, ``video`` (``Window``), ``events``
  (``Event``), ``render`` (``Renderer``), ``surface``/``pixels`` (``Surface``,
  ``Texture``), ``audio`` (``AudioDevice``), ``joystick``/``gamepad``,
  ``keyboard`` (``get_keyboard_state``, 257 ``SDLK_*`` constants).
* ``sdl3.gpu`` (``Device``, ``Shader``, driver and shader format helpers).
* Default satellites: ``sdl3.image`` (PNG/JPEG/SVG/GIF), ``sdl3.ttf``
  (``Font``), ``sdl3.mixer`` (``Mixer``, ``Audio``, ``Track``), ``sdl3.net``
  (``Address``, ``Stream``, ``Server``, ``DatagramSocket``).
* Optional satellite: ``sdl3.shadercross`` (``PYSDL3_WITH_SHADERCROSS=OFF``
  by default).

C Hardening & Audit (``2026a2``)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

* Memory and refcount audit across all 18 files in ``src/native/`` (no High or
  Medium leaks found).
* ``src/native/shadercross.c`` (``sc_reflect_graphics``): replaced ``"N"`` with
  ``"O"`` plus explicit ``Py_DECREF`` on ``in_list`` / ``out_list``.
* ``src/native/surface.c`` (``pysdl3_surface_wrap``, ``pysdl3_texture_wrap``):
  destroy the SDL handle if wrapper allocation fails.
* ``src/native/render.c`` (``renderer_state``): removed redundant
  ``SDL_DestroyRenderer`` after the parent window is already destroyed.
* ``src/native/ttf.c`` and ``src/native/gpu.c``: propagate
  ``PyModule_AddObjectRef`` errors instead of ignoring them.

Stubs, Docs & Packaging (``2026a2``)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

* ``pyproject.toml``: added ``readme``, ``authors``/``maintainers``,
  ``license``, ``keywords``, ``classifiers``, and ``[project.urls]``.
* Synced stubs and docs: 12 ``SDL_AUDIO_*`` constants, ``Surface`` re-export
  in ``sdl3.image.pyi``, accurate ``sdl3.ttf.Font`` properties, ``keyboard.c``
  in :doc:`architecture`, and updated ``sdl3.gpu`` ``ImportError`` message.
* ``publish.yml``: ``sdist`` for Linux/macOS source installs and precompiled
  Windows wheels (``x86`` 3.8–3.15, ``AMD64`` 3.8–3.15, ``ARM64`` 3.11–3.15).
* Automated publishing to PyPI (Trusted Publishing / OIDC) and GitHub
  Releases.
* Issues **#1–#6** integrated in ``2026a2``:

  * **#1–#5**: ``sdl3.IOStream`` (sync file-like I/O), ``sdl3.asyncio``
    (hybrid ``AsyncIOQueue`` + ``async``/``await``), resource lifecycle and
    documentation clarity, inline example source listings, and expanded
    platform availability (including Linux ``aarch64`` wheels).
  * **#6**: Migrated build backend from ``setuptools``/``setup.py`` to
    ``scikit-build-core``.

Planned
-------

1. Expand existing core modules
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

* **video** (``SDL_video.h``): displays, video modes, cursors, window
  grab/clipboard, OpenGL/Vulkan/Metal helpers.
* **events** (``SDL_events.h``): window events, mouse wheel, text input, file
  drop, touch/pen, and ``push``/``peek``/``filter``/``flush``.
* **render** (``SDL_render.h``): blend modes, clip rect, viewport, render
  targets, logical presentation, geometry, and lines/points.
* **audio** (``SDL_audio.h``): device listing, audio capture, and explicit
  streams.
* **joystick / gamepad**: rumble, LED, hats/balls, GUID, and mappings.
* **keyboard**: scancodes (``SDL_SCANCODE_*``), modifiers (``KMOD_*``), and
  text input.
* **gpu** (``SDL_gpu.h``): command buffers, render/compute/copy passes,
  pipelines, buffers, textures, and samplers.

2. New SDL3 3.4 subsystems
^^^^^^^^^^^^^^^^^^^^^^^^^^

All planned SDL3 3.4 subsystems have initial Pythonic bindings in ``v2026a3``:

* **Input**: ``sdl3.mouse``, ``sdl3.touch`` (including ``SDL_pen`` constants),
  ``sdl3.sensor``, ``sdl3.haptic``.
* **System & utilities**: ``sdl3.timer`` (including ``SDL_time``),
  ``sdl3.system`` (clipboard, hints, log, power, locale, cpuinfo, misc),
  ``sdl3.ui`` (messagebox, tray/dialog guards), ``sdl3.app`` (``SDL_App*``
  callbacks).
* **I/O & storage**: ``sdl3.IOStream``, ``sdl3.asyncio``, ``sdl3.properties``,
  ``sdl3.filesystem``, ``sdl3.storage``, ``sdl3.process``.
* **Media & graphics**: ``sdl3.rect``, ``sdl3.blendmode``, ``sdl3.camera``,
  ``sdl3.vulkan``, ``sdl3.metal`` (macOS/iOS), ``sdl3.gl``.
* **Low-level**: ``sdl3.guid``, ``sdl3.hidapi``, ``sdl3.loadso``,
  ``sdl3.thread`` (``Mutex``, ``AtomicInt``, thread priority).

3. Satellite codecs & extensions
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

* Evaluate opt-in CMake flags for ``SDL3_image`` codecs (WEBP, AVIF, TIFF,
  JXL), ``SDL3_mixer`` codecs (OGG/Vorbis, Opus, FLAC, MP3), and ``SDL3_ttf``
  (HarfBuzz, PlutoSVG).
* Document ``PYSDL3_WITH_SHADERCROSS`` build instructions and mark
  ``sdl3.shadercross`` as optional in ``src/sdl3/__init__.pyi`` if appropriate.

4. CI/CD & packaging
^^^^^^^^^^^^^^^^^^^^

* Upgrade GitHub Actions affected by Node.js 20 deprecation warnings
  (``upload-artifact``, ``download-artifact``, ``action-gh-release``) when
  Node 24 versions are released.
* Retry local Linux build verification via Docker (``glibc`` / ``musl``).
* Convert relative links in ``README.md`` (e.g., ``LICENSE.md``) to absolute
  GitHub URLs so they resolve cleanly on PyPI.
