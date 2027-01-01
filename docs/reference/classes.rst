Classes
=======

.. currentmodule:: sdl3

Resource types (:class:`Window`, :class:`Renderer`, :class:`Surface`,
:class:`Texture`, :class:`AudioDevice`, :class:`AudioStream`, :class:`Joystick`, :class:`Gamepad`,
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
   * - :class:`DisplayMode`
     - Windowing & rendering
     - Read-only snapshot of a display mode
   * - :class:`Renderer`
     - Windowing & rendering
     - 2D hardware/software renderer bound to a :class:`Window`
   * - :class:`Surface`
     - Windowing & rendering
     - CPU-side pixel buffer; supports the buffer protocol (see :doc:`/numpy`)
   * - :class:`Texture`
     - Windowing & rendering
     - GPU-side texture created from a :class:`Surface`
   * - :class:`Event`
     - Events
     - Immutable snapshot of an ``SDL_Event``
   * - :class:`AudioDevice`
     - Audio
     - Opened playback or recording device
   * - :class:`AudioStream`
     - Audio
     - Audio conversion and buffering, bindable to a device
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

   .. classmethod:: from_sdl(fallback="", *, clear=True)

      Build, without raising, an exception from the SDL error of the calling
      thread. ``fallback`` is the message when SDL has none, and ``clear=False``
      leaves the SDL error in place. An out-of-memory error produces
      :class:`SdlMemoryError`.

.. autoclass:: SdlMemoryError
   :show-inheritance:

   An :class:`SdlError` that is also a :class:`MemoryError`, raised when SDL
   reports that it ran out of memory.

Windowing and rendering
-----------------------

.. autoclass:: Window
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

   Related functionality lives in the submodules described in :doc:`modules`:
   ``sdl3.mouse`` (cursors), ``sdl3.system`` (clipboard), ``sdl3.gl``
   (OpenGL contexts), ``sdl3.vulkan`` (instance extensions and loader) and
   ``sdl3.metal``.

.. autoclass:: DisplayMode

   Named tuple with the fields ``display_id``, ``format``, ``width``,
   ``height``, ``pixel_density``, ``refresh_rate``,
   ``refresh_rate_numerator`` and ``refresh_rate_denominator``.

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
   fields on a non-keyboard event), ``0.0``, ``False``, ``""`` or ``()``
   depending on their type.

   ``x`` and ``y`` are integers and only apply to mouse motion and button
   events. Wheel, drop, touch and pen coordinates have their own ``float``
   attributes (``wheel_x``, ``drop_x``, ``touch_x``, ``pen_x``, ...).

   Construct an event to hand it to :func:`push_event`:

   .. code-block:: python

      sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="hello"))

Audio
-----

.. autoclass:: AudioDevice
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: AudioStream
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

   To capture audio, open a recording device and bind a stream to it::

      import time

      import sdl3

      sdl3.init(sdl3.INIT_AUDIO)
      with sdl3.AudioDevice(device_id=sdl3.AUDIO_DEVICE_DEFAULT_RECORDING) as mic:
          with sdl3.AudioStream() as stream:
              stream.bind(mic)
              time.sleep(0.1)
              data = stream.get_data()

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

.. autoclass:: GraphicsPipeline
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: ComputePipeline
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Buffer
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: TransferBuffer
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Texture
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Sampler
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: Fence
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: CommandBuffer
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: RenderPass
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: ComputePass
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

.. autoclass:: CopyPass
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

The following named tuples describe pipelines and render targets. Plain tuples
with the same fields are accepted too.

.. autoclass:: ColorTargetInfo
   :show-inheritance:

.. autoclass:: DepthStencilTargetInfo
   :show-inheritance:

.. autoclass:: ColorTargetDescription
   :show-inheritance:

.. autoclass:: ColorTargetBlendState
   :show-inheritance:

.. autoclass:: VertexBufferDescription
   :show-inheritance:

.. autoclass:: VertexAttribute
   :show-inheritance:

.. autoclass:: RasterizerState
   :show-inheritance:

.. autoclass:: DepthStencilState
   :show-inheritance:

.. autoclass:: StencilOpState
   :show-inheritance:
