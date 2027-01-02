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
   * - :func:`get_pixel_format_details`
     - Windowing & rendering
     - Describe a pixel format
   * - :func:`get_pixel_format_name`
     - Windowing & rendering
     - Return the SDL name of a pixel format
   * - :func:`get_version`
     - Info & errors
     - Return linked SDL version as ``(major, minor, micro)``
   * - :func:`get_platform`
     - Info & errors
     - Return the platform name
   * - :func:`get_revision`
     - Info & errors
     - Return the SDL revision string
   * - :func:`get_error`
     - Info & errors
     - Return the last SDL error message
   * - :func:`set_error`
     - Info & errors
     - Set the SDL error from a string or an exception
   * - :func:`clear_error`
     - Info & errors
     - Clear the SDL error
   * - :func:`check_error`
     - Info & errors
     - Raise :class:`SdlError` if an SDL error is set
   * - :func:`error_scope`
     - Info & errors
     - Isolate the SDL error of a block
   * - :func:`get_displays`
     - Video & displays
     - Return connected display instance IDs
   * - :func:`get_primary_display`
     - Video & displays
     - Return the primary display ID
   * - :func:`get_display_name`
     - Video & displays
     - Return the name of a display
   * - :func:`get_display_bounds`
     - Video & displays
     - Return a display area as ``(x, y, w, h)``
   * - :func:`get_display_usable_bounds`
     - Video & displays
     - Return a display area minus system bars
   * - :func:`get_display_content_scale`
     - Video & displays
     - Return the content scale of a display
   * - :func:`get_current_display_mode`
     - Video & displays
     - Return the current :class:`DisplayMode`
   * - :func:`get_fullscreen_display_modes`
     - Video & displays
     - List exclusive fullscreen modes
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
   * - :func:`push_event`
     - Events
     - Add an :class:`Event` to the queue
   * - :func:`peek_events`
     - Events
     - List queued events without removing them
   * - :func:`has_event`
     - Events
     - Check whether an event type is queued
   * - :func:`flush_event`
     - Events
     - Discard queued events of one type
   * - :func:`flush_events`
     - Events
     - Discard queued events in a range of types
   * - :func:`set_event_filter`
     - Events
     - Drop events a callback rejects
   * - :func:`add_event_watch`
     - Events
     - Call a function for every event
   * - :func:`remove_event_watch`
     - Events
     - Remove an event watcher
   * - :func:`get_audio_playback_devices`
     - Audio devices
     - Return playback device IDs
   * - :func:`get_audio_recording_devices`
     - Audio devices
     - Return recording device IDs
   * - :func:`get_audio_device_name`
     - Audio devices
     - Return the name of an audio device
   * - :func:`get_audio_device_format`
     - Audio devices
     - Return the format of an audio device
   * - :func:`get_keyboard_state`
     - Input
     - Return set of currently held ``K_*`` key codes
   * - :func:`get_mod_state`
     - Input
     - Return the current ``KMOD_*`` modifier mask
   * - :func:`set_mod_state`
     - Input
     - Set the modifier mask reported by SDL
   * - :func:`get_key_name`
     - Input
     - Human-readable name of a key code
   * - :func:`get_scancode_name`
     - Input
     - Human-readable name of a scancode
   * - :func:`get_key_from_scancode`
     - Input
     - Convert a scancode to a key code
   * - :func:`get_scancode_from_key`
     - Input
     - Convert a key code to ``(scancode, modstate)``
   * - :func:`start_text_input`
     - Input
     - Start Unicode text input in a :class:`Window`
   * - :func:`stop_text_input`
     - Input
     - Stop Unicode text input in a :class:`Window`
   * - :func:`text_input_active`
     - Input
     - Whether text input is enabled for a :class:`Window`
   * - :func:`set_text_input_area`
     - Input
     - Set where text is being typed, for input methods
   * - :func:`get_joysticks`
     - Input
     - Return connected joystick instance IDs
   * - :func:`get_gamepads`
     - Input
     - Return connected gamepad instance IDs
   * - :func:`add_gamepad_mapping`
     - Input
     - Add or update a gamepad mapping string
   * - :func:`add_gamepad_mappings_from_file`
     - Input
     - Load gamepad mappings from a file
   * - :func:`get_gamepad_mapping`
     - Input
     - Return the mapping registered for a GUID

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

.. autofunction:: get_revision

.. autofunction:: get_error

.. autofunction:: set_error

.. autofunction:: clear_error

.. autofunction:: check_error

.. autofunction:: error_scope

The SDL error is per thread. :func:`error_scope` clears it when the block is
entered and when it is left, so call :func:`check_error` inside the block if
you want to act on it. With ``bridge=True`` an :class:`Exception` leaving the
block is stored with :func:`set_error`, which is useful in a callback whose
caller reads the SDL error. The exception itself is never suppressed.

.. code-block:: python

   with sdl3.error_scope(bridge=True):
       load_level()  # if this raises, sdl3.get_error() has the message

Pixel formats
-------------

These need no initialization. See :class:`PixelFormatDetails` and
:class:`Palette`.

.. autofunction:: get_pixel_format_details

.. autofunction:: get_pixel_format_name

Video and displays
------------------

These need the video subsystem. Display IDs come from :func:`get_displays`.

.. autofunction:: get_displays

.. autofunction:: get_primary_display

.. autofunction:: get_display_name

.. autofunction:: get_display_bounds

.. autofunction:: get_display_usable_bounds

.. autofunction:: get_display_content_scale

.. autofunction:: get_current_display_mode

.. autofunction:: get_fullscreen_display_modes

Events
------

.. autofunction:: pump_events

.. autofunction:: poll_event

.. autofunction:: poll_events

.. autofunction:: wait_event

.. autofunction:: push_event

.. autofunction:: peek_events

.. autofunction:: has_event

.. autofunction:: flush_event

.. autofunction:: flush_events

.. autofunction:: set_event_filter

.. autofunction:: add_event_watch

.. autofunction:: remove_event_watch

Event filters and watchers run from the functions in this section, in the
thread that calls them, once SDL has finished handling the event. Inside a
callback you can therefore use any ``sdl3`` function, including
:func:`remove_event_watch` and :func:`quit`. Consequences to keep in mind:

* Events caused by other calls (for example resizing a window), or by SDL's own
  threads, reach the callbacks at the next event function call. Unlike with
  ``SDL_AddEventWatch``, a watcher therefore cannot redraw during a modal live
  resize, use a window while it is being destroyed, or react in time to mobile
  lifecycle events.
* :func:`push_event` runs the callbacks before it returns. Inside a callback it
  only queues the event, returns ``True``, and the callbacks see the event at
  the next event function call.
* If several threads call event functions, callbacks may run concurrently, and
  :func:`push_event` may return ``True`` for an event that another thread is
  still filtering.
* :func:`quit` removes the filter and every watcher, as does shutting down the
  event subsystem in any other way.

:func:`pump_events`, :func:`poll_event`, :func:`poll_events` and
:func:`wait_event` also run the callbacks of file dialogs and tray entries, and
raise :class:`SdlError` if a dialog failed; see :mod:`sdl3.ui`.

Inside the ``event`` callback of :func:`sdl3.app.run` the event functions do not
pump, because SDL is still iterating over the events it pumped.

When :func:`sdl3.app.run` returns it has shut SDL down as :func:`quit` does:
windows, renderers, mixers and every other object created before are closed.

Audio devices
-------------

.. autofunction:: get_audio_playback_devices
.. autofunction:: get_audio_recording_devices
.. autofunction:: get_audio_device_name
.. autofunction:: get_audio_device_format

Input
-----

.. autofunction:: get_keyboard_state

.. autofunction:: get_mod_state

.. autofunction:: set_mod_state

.. autofunction:: get_key_name

.. autofunction:: get_scancode_name

.. autofunction:: get_key_from_scancode

.. autofunction:: get_scancode_from_key

.. autofunction:: start_text_input

.. autofunction:: stop_text_input

.. autofunction:: text_input_active

.. autofunction:: set_text_input_area

.. autofunction:: get_joysticks

.. autofunction:: get_gamepads

.. autofunction:: add_gamepad_mapping

.. autofunction:: add_gamepad_mappings_from_file

.. autofunction:: get_gamepad_mapping

Satellite modules
-----------------

.. currentmodule:: sdl3.image

.. autofunction:: load

.. autofunction:: load_animation

.. autofunction:: load_bytes

.. autofunction:: load_io

.. autofunction:: load_texture

.. autofunction:: load_texture_bytes

.. autofunction:: load_texture_io

.. autofunction:: save_jpg

.. autofunction:: save_png

.. autofunction:: save_webp

.. currentmodule:: sdl3.net

.. autofunction:: resolve_hostname

.. autofunction:: connect

.. autofunction:: get_version

.. autofunction:: get_local_addresses

.. autofunction:: compare_addresses

.. autofunction:: wait_any

.. autofunction:: simulate_resolution_loss

.. currentmodule:: sdl3.gpu

.. autofunction:: get_num_drivers

.. autofunction:: get_driver

.. autofunction:: get_drivers

.. autofunction:: supports_shader_formats

``sdl3.sound`` (optional module, see :ref:`install-sound`) provides:

.. py:function:: sdl3.sound.decode_file(path, ext=None)

   Decode a whole file into a named tuple ``(data, format, channels, freq)``.

.. py:function:: sdl3.sound.get_decoders()

   Return ``(description, extensions)`` for every decoder in this build.

``sdl3.shadercross`` (optional module, see :ref:`install-shadercross`) provides
``get_hlsl_shader_formats()``, ``get_spirv_shader_formats()``,
``compile_spirv_from_hlsl()``, ``compile_dxbc_from_spirv()``,
``compile_dxil_from_spirv()``, ``transpile_msl_from_spirv()``, and
``reflect_graphics_spirv()``.

``sdl3.gfx`` (optional module, see :ref:`install-gfx`). ``color`` is anything
accepted by ``renderer.draw_color``; points are ``(x, y)`` and rectangles
``(x, y, w, h)``, or the types of :mod:`sdl3.rect`. Options after ``*`` are
keyword-only.

.. currentmodule:: sdl3.gfx

.. py:function:: aa_line(renderer, start, end, color)

   Draw an antialiased line.

.. py:function:: thick_line(renderer, start, end, width, color)

   Draw a line with a width of 1 to 1000.

.. py:function:: circle(renderer, x, y, radius, color, *, aa=False)

   Draw the outline of a circle, antialiased if ``aa`` is true.

.. py:function:: filled_circle(renderer, x, y, radius, color)

   Draw a filled circle.

.. py:function:: ellipse(renderer, x, y, rx, ry, color, *, aa=False)

   Draw the outline of an ellipse, antialiased if ``aa`` is true.

.. py:function:: filled_ellipse(renderer, x, y, rx, ry, color)

   Draw a filled ellipse.

.. py:function:: arc(renderer, x, y, radius, start, end, color)

   Draw part of a circle from ``start`` to ``end``, in whole degrees clockwise
   from the positive x axis. If ``end`` is before ``start``, the arc goes through
   0. A span of 360 or more draws the whole circle.

.. py:function:: pie(renderer, x, y, radius, start, end, color, *, filled=False)

   Draw an arc closed through its center. Angles work as in :func:`arc`.

.. py:function:: rounded_rect(renderer, rect, radius, color, *, filled=False)

   Draw a rectangle with rounded corners. ``radius`` is limited to half of the
   shorter side.

.. py:function:: polygon(renderer, points, color, *, filled=False, aa=False)

   Draw a closed polygon through 3 to 65535 points. Where a filled polygon
   crosses itself, the even-odd rule applies. ``filled`` and ``aa`` cannot be
   combined.

.. py:function:: bezier(renderer, points, steps, color)

   Draw a Bezier curve with 3 to 20 control points, as ``steps`` (2 to 1000) line
   segments per control point.

.. py:function:: rotozoom(surface, angle, zoom=1.0, smooth=True)

   Return a copy of a :class:`~sdl3.Surface`, rotated counterclockwise by
   ``angle`` degrees and scaled by ``zoom`` (at least 0.001). It is large enough
   for the whole image, and the corners are transparent. ``smooth`` interpolates
   between pixels, but leaves out the last row and column of a side with an even
   length.

   Like the two functions below, it returns an RGBA32 surface and raises
   ``ValueError`` if the input or the result would exceed 16384 pixels on a side,
   or the result 67108864 pixels in total.

.. py:function:: zoom(surface, zoom_x, zoom_y, smooth=True)

   Return a scaled copy. A negative factor also flips that axis.

.. py:function:: shrink(surface, factor_x, factor_y)

   Return a copy reduced by whole factors, averaging each box of pixels.
