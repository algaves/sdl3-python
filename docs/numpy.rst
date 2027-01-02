Buffers and NumPy
=================

NumPy is optional: ``sdl3`` never imports it. Install it yourself or with the
extra, ``pip install "sdl3-python[numpy]"``.

Surface pixels
--------------

A :class:`~sdl3.Surface` implements the buffer protocol, so ``memoryview`` and
``np.asarray`` see its pixels without copying them.

.. code-block:: python

   import numpy as np
   import sdl3

   surface = sdl3.Surface(320, 240)  # PIXELFORMAT_RGBA32
   pixels = np.asarray(surface)      # shape (240, 320, 4), dtype uint8
   pixels[:, :] = (30, 60, 90, 255)
   pixels[100:140, 140:180, 0] = 255

* The shape is ``(height, width, bytes per pixel)``, or ``(height, width)`` for
  1 byte per pixel. FOURCC and sub-byte formats raise :class:`BufferError`.
* Channels are in **memory order**. ``PIXELFORMAT_RGBA32`` is R, G, B, A;
  ``PIXELFORMAT_RGBA8888`` is the reverse on little-endian machines. Surfaces
  from ``sdl3.image`` and ``Font.render_text`` may use other orders: check
  ``surface.format``.
* Rows can be padded (``surface.pitch``), which is common with
  ``PIXELFORMAT_RGB24``. NumPy handles that through strides, but functions that
  need contiguous bytes, such as ``IOStream.from_bytes``, raise
  :class:`BufferError` for a padded surface.
* Views stay valid after :meth:`~sdl3.Surface.close`: the surface refuses new
  operations, and its memory is freed when the last view is gone.

Creating and updating
---------------------

These always copy. Arrays may have any strides but must be ``uint8``.

.. code-block:: python

   surface = sdl3.Surface.from_array(pixels)    # RGB24 or RGBA32
   surface.update(pixels[:, ::-1])              # same shape: mirror it
   raw = sdl3.Surface.from_buffer(data, 64, 64, sdl3.PIXELFORMAT_RGBA32)

To draw an array, upload it through a surface:

.. code-block:: python

   texture = renderer.create_texture_from_surface(sdl3.Surface.from_array(pixels))

Audio samples
-------------

Audio, GPU transfer buffers, ``IOStream``, networking and storage accept
C-contiguous arrays directly. A non-contiguous array (``wave[::2]``) is
rejected: pass ``np.ascontiguousarray(wave[::2])``.

.. code-block:: python

   sdl3.init_subsystem(sdl3.INIT_AUDIO)
   t = np.arange(48000) / 48000
   wave = (0.2 * np.sin(2 * np.pi * 440 * t)).astype(np.float32)

   with sdl3.AudioDevice() as device, sdl3.AudioStream(48000, sdl3.SDL_AUDIO_F32, 1) as stream:
       stream.bind(device)
       stream.put_data(wave)
       stream.flush()
       sdl3.timer.delay(1000)
