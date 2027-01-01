Classes
=======

.. currentmodule:: sdl3

Resource types (:class:`Window`, :class:`Renderer`, :class:`Surface`,
:class:`Texture`, :class:`AudioDevice`, :class:`Joystick`, :class:`Gamepad`,
and the satellite-module classes below) optionally support the Python context
manager protocol (``with ... as ...:``) and expose attributes as Python
properties. Every failing SDL3 call raises :class:`SdlError`.

Resource lifecycle (``with``, ``.close()``, and ``del``)
--------------------------------------------------------

* ``with ... as ...:`` is **optional** on resource types.
* Calling ``.close()`` releases the underlying SDL handle deterministically.
* ``del obj`` only unbinds a Python reference; the C finalizer (``tp_dealloc``)
  runs and frees the SDL handle only when the reference count reaches zero.

.. list-table::
   :header-rows: 1
   :widths: 22 22 56

   * - Class
     - Category
     - Description
   * - :class:`SdlError`
     - Exceptions
     - Exception raised when an SDL3 call fails
   * - :class:`Window`
     - Windowing & rendering
     - SDL3 window handle and properties
   * - :class:`Renderer`
     - Windowing & rendering
     - 2D hardware/software renderer bound to a :class:`Window`
   * - :class:`Surface`
     - Windowing & rendering
     - CPU-side pixel buffer (from ``sdl3.image`` or ``Font.render_text``)
   * - :class:`Texture`
     - Windowing & rendering
     - GPU-side texture created from a :class:`Surface`
   * - :class:`Event`
     - Events
     - Immutable snapshot of an ``SDL_Event``
   * - :class:`AudioDevice`
     - Audio
     - Audio playback device with an attached stream
   * - :class:`Joystick`
     - Input devices
     - Raw joystick device handle
   * - :class:`Gamepad`
     - Input devices
     - Standardized gamepad device handle

Exceptions
----------

.. autoclass:: SdlError
   :show-inheritance:

   Raised whenever an underlying SDL3 call reports failure. The exception
   message is populated from ``SDL_GetError()`` (see :func:`get_error`).

Windowing and rendering
-----------------------

.. autoclass:: Window
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Renderer
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Surface
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Texture
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

Events
------

.. autoclass:: Event
   :members:
   :undoc-members:
   :show-inheritance:

   Inapplicable ``Event`` attributes return ``0`` (for example, keyboard
   fields on a non-keyboard event).

Audio
-----

.. autoclass:: AudioDevice
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

Input devices
-------------

.. autoclass:: Joystick
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Gamepad
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

Satellite-module classes
------------------------

These classes live in their respective wrapper submodules and are available
when sdl3-python was built with the matching satellite library.

.. currentmodule:: sdl3.ttf

.. autoclass:: Font
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. currentmodule:: sdl3.mixer

.. autoclass:: Mixer
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Audio
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Track
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. currentmodule:: sdl3.net

.. autoclass:: Address
   :members:
   :undoc-members:
   :show-inheritance:

.. autoclass:: Stream
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Server
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: DatagramSocket
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. currentmodule:: sdl3.gpu

.. autoclass:: Device
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Shader
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__
