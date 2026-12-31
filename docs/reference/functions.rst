Functions
=========

.. currentmodule:: sdl3

Module-level functions in :mod:`sdl3` are grouped by subsystem below.

.. list-table::
   :header-rows: 1
   :widths: 28 24 48

   * - Function
     - Category
     - Summary
   * - :func:`init`
     - Initialization & lifecycle
     - Initialize SDL subsystems (video by default)
   * - :func:`quit`
     - Initialization & lifecycle
     - Shut down all initialized SDL subsystems
   * - :func:`init_subsystem`
     - Initialization & lifecycle
     - Initialize a specific set of SDL subsystems
   * - :func:`quit_subsystem`
     - Initialization & lifecycle
     - Shut down a specific set of SDL subsystems
   * - :func:`was_init`
     - Initialization & lifecycle
     - Return bitmask of initialized subsystems
   * - :func:`get_version`
     - Info & errors
     - Return linked SDL version as ``(major, minor, micro)``
   * - :func:`get_platform`
     - Info & errors
     - Return the platform name
   * - :func:`get_error`
     - Info & errors
     - Return the last SDL error message
   * - :func:`pump_events`
     - Events
     - Poll the OS and push events onto the SDL queue
   * - :func:`poll_event`
     - Events
     - Return the next pending :class:`Event`, or ``None``
   * - :func:`poll_events`
     - Events
     - Iterate over all pending :class:`Event` objects
   * - :func:`wait_event`
     - Events
     - Wait up to ``timeout_ms`` ms for an :class:`Event`
   * - :func:`get_keyboard_state`
     - Input
     - Return set of currently held ``SDLK_*`` key codes
   * - :func:`get_joysticks`
     - Input
     - Return connected joystick instance IDs
   * - :func:`get_gamepads`
     - Input
     - Return connected gamepad instance IDs

Initialization and lifecycle
----------------------------

.. autofunction:: init

.. autofunction:: quit

.. autofunction:: init_subsystem

.. autofunction:: quit_subsystem

.. autofunction:: was_init

Version, platform, and errors
-----------------------------

.. autofunction:: get_version

.. autofunction:: get_platform

.. autofunction:: get_error

Events
------

.. autofunction:: pump_events

.. autofunction:: poll_event

.. autofunction:: poll_events

.. autofunction:: wait_event

Input
-----

.. autofunction:: get_keyboard_state

.. autofunction:: get_joysticks

.. autofunction:: get_gamepads

Satellite modules
-----------------

.. currentmodule:: sdl3.image

.. autofunction:: load

.. autofunction:: save_png

.. autofunction:: load_texture

.. currentmodule:: sdl3.net

.. autofunction:: resolve_hostname

.. autofunction:: connect

.. currentmodule:: sdl3.gpu

.. autofunction:: get_num_drivers

.. autofunction:: get_driver

.. autofunction:: supports_shader_formats

``sdl3.shadercross`` (opt-in build) provides
``get_hlsl_shader_formats()``, ``get_spirv_shader_formats()``,
``compile_spirv_from_hlsl()``, ``compile_dxbc_from_spirv()``,
``compile_dxil_from_spirv()``, ``transpile_msl_from_spirv()``, and
``reflect_graphics_spirv()``.
