Architecture
============

Package layout
--------------

``src/sdl3/__init__.py`` is a thin Python shim that re-exports everything from
the C extension ``sdl3._sdl3`` (the compiled module named ``_sdl3`` inside the
``sdl3`` package).

Native sources live in ``src/native/``:

* ``common.c`` — shared helpers and error translation
* ``init.c`` — ``init``, ``quit``, ``get_version``, ``get_platform``
* ``events.c`` — ``Event`` and event queue functions
* ``video.c`` — ``Window``
* ``render.c`` — ``Renderer``
* ``audio.c`` — ``AudioDevice``
* ``joystick.c`` — ``Joystick``, ``Gamepad``, ``get_joysticks``, ``get_gamepads``
* ``keycodes.c`` — the ``SDLK_*`` key code constants
* ``module.c`` — module definition and type registration

Errors
------

Every failing SDL3 call is translated into :class:`sdl3.SdlError` using the
message from ``SDL_GetError()``.

Typing
------

``src/sdl3/_sdl3.pyi`` holds manual type stubs for the C extension so mypy
strict mode can check code using ``sdl3``.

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

``setup.py`` defines a custom ``setuptools`` ``build_ext`` that invokes CMake.
CMake fetches SDL3 3.4.22 with ``FetchContent`` and builds it statically; the
linked extension is placed in ``src/sdl3/`` as ``_sdl3<EXT_SUFFIX>`` (for
example ``_sdl3.cpython-314-x86_64-linux-gnu.so``). If ``Python.h`` is missing,
the build fetches the CPython headers automatically.
