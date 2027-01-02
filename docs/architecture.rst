Architecture
============

Package layout
--------------

``src/sdl3/`` is itself a native package: its initializer is the compiled C
module ``__init__<EXT_SUFFIX>``. There is no ``__init__.py`` and no
separately importable C extension module; ``import sdl3`` loads the package
initializer directly. During initialization it registers the core API, imports
the compiled satellite wrappers, removes their raw backing names from the
package namespace, and builds ``sdl3.__all__``. Accessing a satellite that was
not compiled in goes through a small ``__getattr__`` hook, which imports its
wrapper and surfaces the wrapper's clear ``ImportError``.

Native sources live in ``src/native/``:

* ``common.c`` — shared helpers and error translation
* ``error.c`` — ``SdlMemoryError``, ``set_error``, ``clear_error``,
  ``check_error``, ``error_scope``, ``SdlError.from_sdl``
* ``init.c`` — ``init``, ``quit``, ``get_version``, ``get_platform``,
  ``get_error``
* ``events.c`` — ``Event`` and event queue/filter/watcher functions
* ``video.c`` — ``Window``, ``DisplayMode``, display enumeration
* ``render.c`` — ``Renderer``, blend/clip/viewport/logical presentation,
  texture creation, and geometry drawing
* ``surface.c`` — ``Surface`` and ``Texture`` wrapper types
* ``audio.c`` — ``AudioDevice``, ``AudioStream``, device discovery and capture
* ``joystick.c`` — ``Joystick``, ``Gamepad``, rumble/LED/hats/balls, GUID,
  and gamepad mappings
* ``keyboard.c`` — ``get_keyboard_state``, modifier state, name conversions,
  and text input helpers
* ``keycodes.c`` — the ``K_*``, ``SCANCODE_*``, and ``KMOD_*`` constants
* ``iostream.c`` — ``IOStream`` (synchronous file-like wrapper over ``SDL_IOStream``)
* ``asyncio.c`` — ``sdl3.asyncio`` native backing (``AsyncIO``, ``AsyncIOQueue``,
  ``load_file``)
* ``image.c`` — ``sdl3.image`` (SDL3_image)
* ``ttf.c`` — ``sdl3.ttf`` (``Font``, SDL3_ttf)
* ``mixer.c`` — ``sdl3.mixer`` (``Mixer``, ``Audio``, ``Track``, SDL3_mixer)
* ``net.c`` — ``sdl3.net`` (``Address``, ``Stream``, ``Server``,
  ``DatagramSocket``, SDL3_net)
* ``gpu.c`` — ``sdl3.gpu`` (``Device``, ``CommandBuffer``, passes and resources,
  SDL_gpu)
* ``shadercross.c`` — optional ``sdl3.shadercross`` bindings
* ``gfx.c`` — optional ``sdl3.gfx`` bindings (SDL3_gfx)
* ``module.c`` — module definition and type registration

Satellite Python wrappers live alongside the native package initializer as
``src/sdl3/{image,ttf,mixer,net,gpu,shadercross,asyncio}.py``; each re-exports the
symbols implemented by the same compiled initializer and raises a clear
``ImportError`` when the corresponding ``PYSDL3_HAS_*`` build flag is absent
(with ``src/sdl3/asyncio.py`` also providing the ``async``/``await`` helpers on
top of ``asyncio.c``).
The raw satellite backing names are removed from the ``sdl3`` namespace after
the wrappers are loaded, so the public API is ``sdl3.image`` etc. rather than
flat ``sdl3.image_load``-style names.

Errors
------

Every failing SDL3 call is translated into :class:`sdl3.SdlError` using the
message from ``SDL_GetError()``. An out-of-memory error raises
:class:`sdl3.SdlMemoryError`, which is also a :class:`MemoryError`. The SDL
error is cleared before a call that can fail, so a message never comes from an
earlier operation. The helpers in ``src/native/error.c`` take no module lock
because the SDL error is per thread.

Typing
------

``src/sdl3/__init__.pyi`` and
``src/sdl3/{image,ttf,mixer,net,gpu,shadercross}.pyi`` hold manual type stubs
for the public package surface so mypy strict mode can check code using
``sdl3`` and its satellite submodules.

Python version compatibility
----------------------------

The oldest supported interpreter is Python 3.8 (the last CPython release that
supports Windows 7). Version-dependent C API differences are kept in a single
place: the compatibility shims in ``src/native/common.h`` / ``common.c``
(``Py_NewRef``, ``PyModule_AddObjectRef``, heap types bound to module state)
and the ``Py_mod_*`` slot guards in ``module.c``. Everything else targets the
3.8 C API, and Ruff and mypy are configured against the same floor via
``project.requires-python``. Free-threading declarations compile only where
the interpreter provides the slots (3.13+), and the module lock discipline
works the same on GIL builds.

All interpreter-version and OS differences are handled through compile-time
macros injected by CMake (``PYSDL3_PY_VERSION = major * 100 + minor``: Python
3.8 → 308, 3.14 → 314). Feature code checks boundaries using
``PYSDL3_PY_AT_LEAST(major, minor)`` / ``PYSDL3_PY_BEFORE(major, minor)`` and
never reads raw ``PY_VERSION_HEX``. Platform code checks exactly one
``PYSDL3_OS_*`` macro; free-threading remains on the Python header's
``Py_GIL_DISABLED``, which is orthogonal to version and platform.

``common.h`` defines the contract: when CMake does not inject the macros (IDEs,
standalone builds), it falls back to deriving them from ``PY_MAJOR_VERSION`` /
``PY_MINOR_VERSION``, and it raises a compile-time error if the injected value
does not match the Python headers (catches stale CMake caches). All shim logic
lives in ``common.h`` / ``common.c`` plus the ``Py_mod_*`` slot guards in
``module.c``; the rest of the extension targets the Python 3.8 C API baseline.

Threading and module state
--------------------------

The extension uses PEP 489 multi-phase initialization with per-module state:
``SdlError``, the SDL generation counter, the module lock, and every heap type
live in ``ModuleState`` instead of process globals, so the module can declare
``Py_mod_gil = Py_MOD_GIL_NOT_USED`` and stay GIL-free under free-threaded
CPython (3.14t/3.15t). All SDL calls and handle lifetimes run under a
per-module lock; Python allocations and error raising happen outside it, and
owned references are decref'd after unlocking. Subinterpreters are rejected
via ``Py_mod_multiple_interpreters`` because SDL is process-global.

Build flow
----------

In ``2026a2`` (#6), the build backend migrated from ``setuptools``/``setup.py``
to ``scikit-build-core``, which invokes CMake directly from
``pyproject.toml``. CMake fetches SDL3 3.4.22 with ``FetchContent`` and builds
it statically, together with the default satellite libraries (SDL3_image
3.4.10, SDL3_ttf 3.2.2, SDL3_mixer 3.2.6, SDL3_net 3.2.0). These share the
single static SDL3 instance and are linked into one native package initializer
placed in ``src/sdl3/`` as ``__init__<EXT_SUFFIX>`` (for example
``__init__.cpython-314-x86_64-linux-gnu.so``). SDL3_image and SDL3_ttf use
system libpng and FreeType (``SDL*_VENDORED=OFF``); SDL3_mixer is built without
external codec libraries; SDL3_net has no external dependencies. If
``Python.h`` is missing, the build fetches the CPython headers automatically.

CMake options ``PYSDL3_WITH_IMAGE``, ``PYSDL3_WITH_TTF``, ``PYSDL3_WITH_MIXER``,
and ``PYSDL3_WITH_NET`` default to ``ON``. ``PYSDL3_WITH_SHADERCROSS`` defaults
to ``OFF`` because SDL_shadercross has no release tags and requires large
vendored submodules (SPIRV-Cross, SPIRV-Tools, SPIRV-Headers, DXC). When
enabled, the extension defines ``PYSDL3_HAS_SHADERCROSS`` and registers the
shader compilation/reflection functions; otherwise ``sdl3.shadercross`` raises
a clear ``ImportError`` when accessed or imported. Disabled satellite modules
are omitted from the initializer so the corresponding wrapper reports that it
was not built.
