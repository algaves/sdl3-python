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
   * - :class:`Palette`
     - Windowing & rendering
     - Color table of indexed surfaces
   * - :class:`PixelFormatDetails`
     - Windowing & rendering
     - Immutable description of a pixel format
   * - :class:`Texture`
     - Windowing & rendering
     - GPU-side texture owned by a :class:`Renderer`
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

.. autoclass:: Palette
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

   ``Palette(ncolors)`` holds 1 to 256 colors, opaque white at first. It supports
   ``len()``, iteration, indexing and assignment, and is used through
   :attr:`Surface.palette`:

   .. code-block:: python

      surface = sdl3.Surface(16, 16, sdl3.PIXELFORMAT_INDEX8)
      with sdl3.Palette(256) as palette:
          palette.set_colors([(0, 0, 0), (255, 128, 0)])
          surface.palette = palette  # the surface keeps its own reference
      rgba = surface.convert(sdl3.PIXELFORMAT_RGBA32)

   Each read of :attr:`Surface.palette` returns a new handle to the same palette.
   Handles are closed by :func:`quit`.

.. autoclass:: PixelFormatDetails
   :members:
   :undoc-members:

   Returned by :func:`get_pixel_format_details`. It is a plain value and stays
   usable after :func:`quit`. ``map_rgba(color)`` or ``map_rgba(r, g, b, a)``
   returns a pixel value and ``get_rgba(pixel)`` reverses it. Indexed formats
   need ``palette=``. Formats without packed color channels (YUV and the array
   formats of 16-bit or float channels) raise ``ValueError``.

.. autoclass:: Texture
   :members:
   :undoc-members:
   :show-inheritance:
   :special-members: __enter__, __exit__

   Created by :meth:`Renderer.create_texture` or
   :meth:`Renderer.create_texture_from_surface`:

   .. code-block:: python

      from sdl3.blendmode import BlendMode

      with renderer.create_texture(
          256, 256, access=sdl3.TEXTUREACCESS_STREAMING, format=sdl3.PIXELFORMAT_RGBA32
      ) as tex:
          tex.blend_mode = BlendMode.BLEND
          tex.scale_mode = sdl3.SCALEMODE_NEAREST
          tex.color_mod = (255, 200, 150)
          tex.alpha_mod = 200

          tex.update(bytes(128 * 128 * 4), rect=(0, 0, 128, 128))

          with tex.lock() as view:  # shape (256, 256, 4)
              view[10, 20, 0] = 255
              # np.asarray(view)[:] = frame
              # view.cast("B")[:] = frame_bytes

          renderer.draw_texture_rotated(
              tex, x=320, y=240, angle=45.0, center=(128, 128), flip=sdl3.FLIP_HORIZONTAL
          )

   ``update()`` and ``lock()`` take pixels in the texture's own ``format`` and need a
   ``rect`` that is inside the texture. They raise ``ValueError`` for YUV (FOURCC)
   formats.

   ``lock()`` only works with ``TEXTUREACCESS_STREAMING`` and differs from
   ``SDL_LockTexture()``: the view is a private buffer, not SDL's memory.

   - It starts zeroed, so write every pixel; the rest becomes zero in the texture.
   - It is copied to the texture when the block ends, and discarded if the block
     raises. Until then the texture can be drawn with its old pixels.
   - Locks may overlap; the block that ends last wins.
   - The view is released at the end of the block. Arrays and slices made from it stay
     valid, but writing to them no longer changes the texture.
   - Closing the texture, its renderer or window, or calling :func:`quit`, inside the
     block is safe, but the end of the block then raises ``ValueError``.

.. _rect-types:

Geometry and colors
~~~~~~~~~~~~~~~~~~~

Every function that takes a rectangle, point, color or vertex accepts the types
below, a tuple, a list, a dict with the field names as keys, or any object with
the matching attributes:

.. code-block:: python

   from sdl3.rect import Color, Rect

   renderer.draw_color = Color.from_hex("#ff8000")
   renderer.draw_color = (255, 128, 0)  # alpha defaults to opaque
   renderer.fill_rect(Rect(10, 20, 100, 50))
   renderer.fill_rect({"x": 10, "y": 20, "w": 100, "h": 50})
   renderer.fill_rect(10, 20, 100, 50)
   renderer.draw_line((0, 0), (64, 64))

A wrong number of values, a missing or unknown key and a color out of range raise
:class:`ValueError`. Integer slots such as :attr:`Renderer.viewport` raise
:class:`TypeError` for floats instead of truncating them.

Plain values use the scale of the slot that receives them: 0 to 255 for
:attr:`Renderer.draw_color` and text colors, 1.0 as full intensity for
:meth:`Renderer.draw_geometry` and ``clear_color`` in :mod:`sdl3.gpu`. The color
types are converted between both: a ``Color``, or the ``ColorTuple`` returned by
:attr:`Renderer.draw_color`, is divided by 255 and an ``FColor``, which must then
be within 0 and 1, is multiplied by 255.

Values returned by the library (:attr:`Renderer.viewport`,
:attr:`Renderer.clip_rect`, :attr:`Renderer.draw_color`, :attr:`Renderer.scale`,
:attr:`Window.position` and the display bounds) are tuples, equal to plain ones,
with named fields and the same methods:

.. code-block:: python

   bounds = sdl3.get_display_bounds(sdl3.get_primary_display())
   x, y, w, h = bounds
   print(bounds.w, bounds.center, bounds.intersects((0, 0, 100, 100)))

.. py:module:: sdl3.rect
   :synopsis: Rectangle, point, color and vertex types.

.. autoclass:: Point
   :members:
   :exclude-members: x, y, w, h, r, g, b, a

.. autoclass:: FPoint
   :members:
   :exclude-members: x, y, w, h, r, g, b, a

.. autoclass:: Rect
   :members:
   :exclude-members: x, y, w, h, r, g, b, a

.. autoclass:: FRect
   :members:
   :exclude-members: x, y, w, h, r, g, b, a

.. autoclass:: Color
   :members:
   :exclude-members: x, y, w, h, r, g, b, a

.. autoclass:: FColor
   :members:
   :exclude-members: x, y, w, h, r, g, b, a

.. autoclass:: Vertex
   :members: as_tuple, as_dict

.. autoclass:: PointTuple
   :members: as_tuple, as_dict

.. autoclass:: FPointTuple
   :members: as_tuple, as_dict

.. autoclass:: RectTuple
   :members: center, contains, intersects, intersection, union, as_tuple, as_dict

.. autoclass:: ColorTuple
   :members: as_tuple, as_dict

.. py:currentmodule:: sdl3

The aliases ``PointLike``, ``FPointLike``, ``RectLike``, ``FRectLike``,
``ColorLike``, ``FColorLike`` and ``VertexLike`` name the accepted inputs in type
annotations.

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
   events; ``xrel`` and ``yrel`` give the relative motion of a motion event as
   floats. Wheel, drop, touch and pen coordinates have their own ``float``
   attributes (``wheel_x``, ``drop_x``, ``touch_x``, ``pen_x``, ...).

   Construct an event to hand it to :func:`push_event`:

   .. code-block:: python

      sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="hello"))

Input helpers
-------------

``sdl3.input`` (``from sdl3 import input``) turns events into per-frame
pressed, held and released queries. Feed each event to ``handle_event()``,
call ``update()`` once per frame, then query. Keys are ``SCANCODE_*`` values or
names such as ``"a"``, ``"space"`` and ``"left"``.

.. autoclass:: sdl3.input.Input
   :members:

.. autoclass:: sdl3.input.KeyboardState

.. autoclass:: sdl3.input.Mouse
   :members:

.. autofunction:: sdl3.input.keys

.. autofunction:: sdl3.input.mouse

Timing
------

.. autoclass:: sdl3.timer.Clock
   :members:

``sdl3.timer.FPSManager`` is an alias of :class:`~sdl3.timer.Clock`.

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

.. currentmodule:: sdl3.sound

.. Written out by hand: autodoc cannot import sdl3.sound, which is off by default.

.. py:class:: Sample(source, ext=None, buffer_size=65536)

   A sound file being decoded to PCM. Supports the context manager and iterator
   protocols; iterating yields the chunks that :meth:`read` returns.

   .. py:classmethod:: from_bytes(data, ext=None, buffer_size=65536)

      Decode data held in memory.

   .. py:method:: read()

      Return the next chunk, or ``b""`` at the end.

   .. py:method:: decode_all()

      Return everything that has not been read yet.

   .. py:method:: seek(ms)

      Continue decoding from ``ms`` milliseconds.

   .. py:method:: rewind()

      Continue decoding from the start.

   .. py:method:: close()

      Free the decoder. Safe to call more than once.

   .. py:attribute:: format
                     channels
                     freq

      Audio format of the decoded data (read-only).

   .. py:attribute:: duration

      Length in milliseconds, or ``None`` when unknown (read-only).

   .. py:attribute:: buffer_size
                     decoder
                     can_seek
                     eof
                     closed

      Chunk size, decoder name and state flags (read-only).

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
