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

``setup.py`` defines a custom ``setuptools`` ``build_ext`` that invokes CMake.
CMake fetches SDL3 3.4.22 with ``FetchContent`` and builds it statically; the
linked extension is placed in ``src/sdl3/`` as ``_sdl3<EXT_SUFFIX>`` (for
example ``_sdl3.cpython-314-x86_64-linux-gnu.so``). If ``Python.h`` is missing,
the build fetches the CPython headers automatically.
