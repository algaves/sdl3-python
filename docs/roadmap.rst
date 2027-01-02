Roadmap
=======

Current version: **2027a0**; **2027a1** is in progress (branch ``release/v2027a1``).

This page tracks SDL3 module coverage, C hardening, stubs/documentation
hygiene, and packaging improvements.

Completed (``2026a0`` – ``2026a2``)
-----------------------------------

Core & Satellites
^^^^^^^^^^^^^^^^^

* Core ``sdl3`` bindings: ``init``, ``video`` (``Window``), ``events``
  (``Event``), ``render`` (``Renderer``), ``surface``/``pixels`` (``Surface``,
  ``Texture``), ``audio`` (``AudioDevice``), ``joystick``/``gamepad``,
  ``keyboard`` (``get_keyboard_state``, 257 ``K_*`` constants).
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

Completed (``2026a3`` – ``2027a0``)
-----------------------------------

* ``v2026a3``: initial Pythonic bindings for SDL3 3.4 subsystems (**#10–#31**),
  Pyodide / WebAssembly support (**#3**), ``PYSDL3_SHARED_SDL`` (**#9**), and
  Android platform/NDK foundation (**#32**, **#35**).
* ``v2027a0``:

  * **#38–#42, #44, #46**: expanded ``keyboard``, ``video``, ``events``,
    ``gpu``, ``render``, ``audio`` (``AudioStream`` & capture), and
    ``joystick``/``gamepad`` bindings.
  * **#43, #45**: opt-in ``PYSDL3_IMAGE_*`` / ``PYSDL3_MIXER_*`` /
    ``PYSDL3_TTF_*`` codec CMake options and ``sdl3.shadercross`` build docs.
  * **#48**: Pythonic ``SDL_error.h`` API (``SdlMemoryError``, ``set_error``,
    ``clear_error``, ``check_error``, ``error_scope``, ``SdlError.from_sdl``).
  * **#47**: NumPy interoperability through the buffer protocol of ``Surface``.

In progress (``2027a1``, this branch)
-------------------------------------

* **#50, #51**: native file dialogs and system tray in ``sdl3.ui``.
* **#52, #53, #56, #62**: pixel formats and palettes, revision and Android
  helpers, unified geometry and color types, ``Texture`` updates.
* **#54, #55**: opt-in ``sdl3.sound`` and ``sdl3.gfx``.
* **#57, #58, #61, #63**: wider ``sdl3.image``, ``sdl3.ttf`` and ``sdl3.net``.
* **#59, #60**: ``sdl3.input`` and ``sdl3.timer.Clock``.

Planned
-------

* **Android on-device verification** (**#33**, **#34**): verify Termux source
  builds and Pydroid 3 runtime behavior on physical devices.

New SDL3 3.4 subsystems
^^^^^^^^^^^^^^^^^^^^^^^

All planned SDL3 3.4 subsystems have initial Pythonic bindings in ``v2026a3``:

* **Input**: ``sdl3.mouse``, ``sdl3.touch`` (including ``SDL_pen`` constants),
  ``sdl3.sensor``, ``sdl3.haptic``.
* **System & utilities**: ``sdl3.timer`` (including ``SDL_time``),
  ``sdl3.system`` (clipboard, hints, log, power, locale, cpuinfo, misc),
  ``sdl3.ui`` (messagebox, file dialogs, tray), ``sdl3.app`` (``SDL_App*``
  callbacks).
* **I/O & storage**: ``sdl3.IOStream``, ``sdl3.asyncio``, ``sdl3.properties``,
  ``sdl3.filesystem``, ``sdl3.storage``, ``sdl3.process``.
* **Media & graphics**: ``sdl3.rect``, ``sdl3.blendmode``, ``sdl3.camera``,
  ``sdl3.vulkan``, ``sdl3.metal`` (macOS/iOS), ``sdl3.gl``.
* **Low-level**: ``sdl3.guid``, ``sdl3.hidapi``, ``sdl3.loadso``,
  ``sdl3.thread`` (``Mutex``, ``AtomicInt``, thread priority).

CI/CD & packaging
^^^^^^^^^^^^^^^^^

* Upgrade GitHub Actions affected by Node.js 20 deprecation warnings
  (``upload-artifact``, ``download-artifact``, ``action-gh-release``) when
  Node 24 versions are released.
* Retry local Linux build verification via Docker (``glibc`` / ``musl``).
* Convert relative links in ``README.md`` (e.g., ``LICENSE.md``) to absolute
  GitHub URLs so they resolve cleanly on PyPI.
