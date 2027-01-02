Modules
=======

``sdl3-python`` exposes a single public Python package, :mod:`sdl3`, whose compiled
native initializer is part of the package itself. There is no separately
importable C extension module.

``sdl3``
--------

.. automodule:: sdl3
   :no-index:

All public symbols are listed in ``sdl3.__all__`` and documented by category:

* :doc:`classes` — :class:`~sdl3.SdlError`, :class:`~sdl3.Window`,
  :class:`~sdl3.DisplayMode`,
  :class:`~sdl3.Renderer`, :class:`~sdl3.Surface`, :class:`~sdl3.Texture`,
  :class:`~sdl3.Event`, :class:`~sdl3.AudioDevice`, :class:`~sdl3.Joystick`,
  and :class:`~sdl3.Gamepad`, plus the satellite-module classes below.
* :doc:`functions` — initialization, version/platform/error queries, event
  queue helpers, input queries, and satellite-module functions.
* :doc:`constants` — ``INIT_*``, ``WINDOW_*``, ``EVENT_*``, ``AUDIO_*``,
  ``K_*``, and satellite-module constants.

I/O modules
-----------

``sdl3.IOStream``
   Synchronous file-like wrapper over ``SDL_IOStream`` supporting context
   management, reading, writing, seeking, and deterministic ``.close()``.

.. py:module:: sdl3.asyncio
   :synopsis: Asynchronous file I/O via SDL_asyncio.

``sdl3.asyncio``
   Hybrid asynchronous I/O surface backed by ``SDL_asyncio``: exposes the
   low-level ``AsyncIOQueue`` API alongside Python ``async``/``await`` helpers.

Extended SDL3 3.4 submodules (``v2026a3``)
-------------------------------------------

* **Input**: ``sdl3.mouse`` (state, warp, visibility, ``Cursor``),
  ``sdl3.touch`` (devices, fingers, ``SDL_pen`` flags/axes),
  ``sdl3.sensor`` (``SensorType``, ``SensorInfo``, ``Sensor``),
  ``sdl3.haptic`` (``get_ids``, ``Haptic`` rumble), ``sdl3.input``
  (``Input`` with per-frame pressed/held/released queries, ``keys``, ``mouse``).
* **Lifecycle, System & UI**: ``sdl3.app`` (``AppResult``, ``run``, ``App``
  over ``SDL_EnterAppMainCallbacks``), ``sdl3.timer`` (ticks, perf counters,
  delays, ``SDL_time``, ``Clock``), ``sdl3.system`` (clipboard, hints, log, power, locale,
  cpuinfo, misc), ``sdl3.ui`` (``message_box``, file dialogs, ``Tray``; see
  below).
* **I/O & Storage**: ``sdl3.properties`` (``MutableMapping`` over
  ``SDL_PropertiesID``), ``sdl3.filesystem`` (``Path``-native queries/ops),
  ``sdl3.storage`` (``Storage`` containers), ``sdl3.process`` (desktop
  subprocess wrapper).
* **Media & Graphics**: :ref:`sdl3.rect <rect-types>` (``Point``, ``FPoint``,
  ``Rect``, ``FRect``, ``Color``, ``FColor``, ``Vertex``), ``sdl3.blendmode`` (``BlendMode``, ``compose``),
  ``sdl3.camera`` (``CameraPosition``, ``Camera``), ``sdl3.vulkan``,
  ``sdl3.metal`` (macOS/iOS), ``sdl3.gl`` (``GLContext`` and attributes).
* **Low-level & Sync**: ``sdl3.guid`` (``GUID``), ``sdl3.hidapi``
  (``HidDevice``), ``sdl3.loadso`` (``SharedObject``), ``sdl3.thread``
  (``Mutex``, ``AtomicInt``, ``ThreadPriority``).

File dialogs and system tray
----------------------------

.. py:module:: sdl3.ui
   :synopsis: Message boxes, native file dialogs and system tray icons.

``sdl3.ui``
   Native dialogs for choosing files and folders::

      def on_pick(paths, filter_index):
          if paths:  # empty if the user cancelled
              load(paths[0])

      ui.open_file_dialog(
          on_pick,
          window=window,
          filters=[("Images", "png;jpg;jpeg"), ("All files", "*")],
          default_location=Path.home(),
          allow_many=True,
      )

   and icons in the system tray with a menu::

      with ui.Tray(icon, tooltip="My app") as tray:
          menu = tray.create_menu()
          menu.add_button("Show window", on_click=window.show)
          muted = menu.add_checkbox("Muted", on_click=toggle_sound)
          menu.add_separator()
          recent = menu.add_submenu("Recent")
          recent.add_button("level1.map", on_click=load_level)
          run_event_loop()

   * Callbacks run in the event functions (``pump_events``, ``poll_event``,
     ``poll_events``, ``wait_event``) and in :func:`sdl3.app.run`, never inside the
     call that shows a dialog or clicks an entry. They wait while an event filter
     or watcher is running.
   * A dialog that fails calls back with ``paths=None``; the event function that
     ran the callback then raises :class:`~sdl3.SdlError`, without losing an event.
     :func:`sdl3.app.run` ends with that error. An exception raised by a callback
     itself goes to :func:`sys.unraisablehook`, except ``SystemExit``,
     ``KeyboardInterrupt`` and the like, which propagate.
   * The ``*_dialog_async`` functions return a :class:`DialogResult` or raise, and
     pump events meanwhile. Other callbacks still need an event function to be
     called.
   * A dialog stays open after :func:`sdl3.quit`. Its callback still runs if the
     platform reports a result; on Linux desktop portals do not.
   * Dialogs and trays need an initialized video subsystem and its main thread. On
     Android, Emscripten and the dummy video driver they raise
     ``NotImplementedError``; :func:`tray_supported` is then ``False``.
   * On macOS a dialog without ``window`` blocks until it is closed.
   * On Linux, dialogs use the desktop portal or ``zenity``, and trays need GTK 3
     and ``libayatana-appindicator3`` or ``libappindicator3``.

.. autofunction:: open_file_dialog
.. autofunction:: save_file_dialog
.. autofunction:: open_folder_dialog
.. autofunction:: open_file_dialog_async
.. autofunction:: save_file_dialog_async
.. autofunction:: open_folder_dialog_async
.. autoclass:: DialogResult
.. autofunction:: tray_supported
.. autoclass:: Tray
   :members:
.. autoclass:: TrayMenu
   :members:
.. autoclass:: TrayEntry
   :members:
.. autofunction:: message_box

Satellite modules
-----------------

Optional binding surfaces ship as Python wrapper submodules on top of the same
native package implementation. Each is compiled in when the matching CMake
option is enabled (``PYSDL3_WITH_IMAGE``, ``PYSDL3_WITH_TTF``,
``PYSDL3_WITH_MIXER``, ``PYSDL3_WITH_NET`` default to ``ON``;
``PYSDL3_WITH_SHADERCROSS``, ``PYSDL3_WITH_SOUND`` and ``PYSDL3_WITH_GFX`` default to
``OFF``). When a module is not built,
importing ``sdl3.<module>`` or accessing it as ``sdl3.<module>`` raises an
``ImportError`` with a message explaining how to rebuild.

.. py:module:: sdl3.image
   :synopsis: Image loading and saving via SDL3_image.

``sdl3.image``
   ``load(path)``, ``load_bytes(data)`` and ``load_io(stream)`` →
   :class:`~sdl3.Surface`; ``load_texture(renderer, path)``,
   ``load_texture_bytes`` and ``load_texture_io`` → :class:`~sdl3.Texture`;
   ``load_animation(source)`` → a list of ``(Surface, delay_ms)``;
   ``save_png``, ``save_jpg`` and ``save_webp``.

   The default build reads PNG, JPEG, GIF, SVG, BMP, TGA, QOI and other simple
   formats and writes PNG and JPEG. WEBP, AVIF, TIFF and JPEG XL need a
   ``PYSDL3_IMAGE_*`` option (see :ref:`install-codecs`); without it they raise
   :class:`~sdl3.SdlError` naming the option.

   The format is detected from the data. The ``type`` argument (such as
   ``"tga"``) is only needed for formats without a signature. Stream functions
   read from the current position to the end and leave the stream open; the
   whole image is copied into memory first.

   The built-in JPEG encoder drops alpha and distinguishes only three quality
   levels: 0-33, 34-66 and 67-100.

.. py:module:: sdl3.ttf
   :synopsis: TrueType font loading and text rendering via SDL3_ttf.

``sdl3.ttf``
   :class:`Font` (``path``, ``size``), also ``Font.from_bytes(data, size)`` and
   ``Font.from_io(stream, size)``. Properties ``size``, ``style``, ``outline``,
   ``kerning``, ``hinting``, ``line_skip`` and the read-only ``ascent``,
   ``descent`` and ``height``. ``measure(text)``, and
   ``render_text(text, color=None, *, fg=None, bg=None, mode="blended",
   wrap_length=None)`` → :class:`~sdl3.Surface`, with the modes ``"solid"``,
   ``"shaded"``, ``"blended"`` and ``"lcd"``. ``wrap_length`` is at most 16384:
   text of more than one line gives a surface that wide. ``TTF_STYLE_*`` and
   ``TTF_HINTING_*`` constants are re-exported.

   A font loaded from bytes or a stream keeps its own copy of the data, so the
   source can be discarded; ``from_io`` reads from the current position and
   leaves the stream open. :func:`sdl3.quit` closes every open font.

   SDL_ttf's text engine API (``TTF_TextEngine`` / ``TTF_Text``, for cached and
   GPU-accelerated layout) was evaluated and is deferred: it needs its own
   objects tied to the lifetime of a renderer or GPU device. To redraw static
   text cheaply, keep the :class:`~sdl3.Texture` made from a rendered surface.

.. py:module:: sdl3.mixer
   :synopsis: Audio mixing and playback via SDL3_mixer.

``sdl3.mixer``
   :class:`Mixer` (default or custom ``freq``/``format``/``channels``),
   :class:`Audio` loaded from a file path, and :class:`Track` objects with
   play/pause/resume/stop/fade and gain control. The default build keeps
   WAVE/AIFF/VOC/AU decoding (no codec libraries required).

.. py:module:: sdl3.net
   :synopsis: TCP and UDP networking via SDL3_net.

``sdl3.net``
   ``resolve_hostname(host, timeout_ms=-1)`` → :class:`Address`,
   ``connect(host, port, timeout_ms=-1)`` → :class:`Stream`,
   :class:`Server` (TCP listener), :class:`Stream` (TCP connection), and
   :class:`DatagramSocket` (UDP send/receive). Networking is initialized
   lazily on first use.

   ``wait_any(sockets, timeout_ms=-1)`` waits for several sockets at once and
   returns those with input; a closed connection counts as input, so the next
   ``recv()`` raises. ``Stream.pending_writes`` and ``Stream.wait_drained()``
   track queued output. Also ``get_version()``, ``get_local_addresses()`` and
   ``compare_addresses()``::

      for sock in net.wait_any([server, *clients], timeout_ms=16):
          if sock is server:
              conn = server.accept(timeout_ms=0)
          else:
              data = sock.recv(timeout_ms=0)

   ``wait_any()`` and ``wait_drained()`` let other threads run. The other
   blocking calls do not: ``accept()`` and ``recv()`` are best called with
   ``timeout_ms=0`` after ``wait_any()``, and ``connect()``,
   ``resolve_hostname()`` and ``DatagramSocket.send()``, which wait while
   resolving or connecting, should be given a finite ``timeout_ms``.

   For testing, ``simulate_resolution_loss(percent)``,
   ``Stream.simulate_packet_loss(percent)`` and
   ``DatagramSocket.simulate_packet_loss(percent)`` imitate a bad network. A
   socket may then be reported ready while ``recv()`` still returns nothing.

.. py:module:: sdl3.gpu
   :synopsis: SDL3_gpu devices, resources, pipelines, command buffers, and passes.

``sdl3.gpu``
   :class:`Device` (``driver``, ``claim_window``, ``release_window``,
   ``swapchain_format``, ``create_shader``), :class:`Shader`, driver queries
   (``get_num_drivers``, ``get_driver``, ``get_drivers``,
   ``supports_shader_formats``), and ``GPU_*`` / ``GPUSHADERSTAGE_*`` constants.

   A :class:`Device` creates :class:`Buffer`, :class:`TransferBuffer`,
   :class:`Texture`, :class:`Sampler`, :class:`GraphicsPipeline` and
   :class:`ComputePipeline` objects. Work is recorded in a
   :class:`CommandBuffer`, inside one :class:`RenderPass`, :class:`ComputePass`
   or :class:`CopyPass` at a time::

      with device.acquire_command_buffer() as cmd:
          texture = cmd.wait_and_acquire_swapchain_texture(window)
          if texture is not None:  # None while the window is hidden
              target = gpu.ColorTargetInfo(texture, clear_color=(0, 0, 0, 1))
              with cmd.begin_render_pass([target]) as render_pass:
                  render_pass.bind_graphics_pipeline(pipeline)
                  render_pass.draw_primitives(3)

   * A command buffer is *recording* until it is submitted or cancelled; using
     it afterwards raises ``ValueError``. So does submitting it with a pass in
     progress, which leaves it recording.
   * ``cancel()`` raises ``ValueError`` once a swapchain texture was acquired,
     as SDL requires such a command buffer to be submitted.
   * The ``with`` block of a command buffer submits it. If the block raises, it
     is cancelled instead, or submitted if it acquired a swapchain texture. The
     block of a pass always ends the pass.
   * A command buffer and its passes may only be used from the thread that
     acquired it; other threads get ``RuntimeError``.
   * ``Device.wait_for_idle()``, ``Device.wait_for_fences()`` and
     ``CommandBuffer.wait_and_acquire_swapchain_texture()`` let other Python
     threads run. Closing the device meanwhile waits for them to return.
   * Resources keep their device alive. ``Device.close()`` and ``sdl3.quit()``
     close everything that was created from it. ``sdl3.quit_subsystem()`` does
     not stop the video subsystem while a device is open.
   * ``TransferBuffer.write()`` and ``read()`` copy the data; the mapped memory
     itself is not exposed. Downloads can be read once the
     :class:`Fence` returned by ``submit_and_acquire_fence()`` is signalled.

   Missing bindings, wrong usage flags and out-of-range copies raise
   ``ValueError``. As in SDL, what a draw or shader does is not checked: vertex
   counts beyond the end of a buffer, shader resource counts that do not match
   the shader code, or a pipeline whose formats differ from the render targets
   have undefined results. ``Device(debug=True)`` enables the checks of SDL and
   of the graphics driver.

.. py:module:: sdl3.shadercross
   :synopsis: HLSL/SPIR-V shader compilation and reflection via SDL_shadercross.

``sdl3.shadercross`` (optional)
   ``compile_spirv_from_hlsl``, ``compile_dxbc_from_spirv``,
   ``compile_dxil_from_spirv``, ``transpile_msl_from_spirv``,
   ``reflect_graphics_spirv``, and format queries. Optional: requires a build
   with ``-DPYSDL3_WITH_SHADERCROSS=ON`` (see :ref:`install-shadercross`);
   otherwise importing the module raises a clear ``ImportError``.

.. py:module:: sdl3.sound
   :synopsis: Audio decoding via SDL_sound.

``sdl3.sound`` (optional)
   Decodes audio files to PCM, without playing them. Requires a build with
   ``-DPYSDL3_WITH_SOUND=ON`` (see :ref:`install-sound`).

   :class:`Sample` opens a path or an :class:`~sdl3.IOStream`;
   ``Sample.from_bytes`` decodes data in memory. Paths are read as they are
   decoded, while the rest of an ``IOStream`` is copied at once (the stream is
   not closed). ``ext`` names the format; it defaults to the path's suffix and
   is required for tracker modules.

   .. code-block:: python

      with sound.Sample("music.ogg") as sample:
          stream = sdl3.AudioStream(sample.freq, sample.format, sample.channels)
          for chunk in sample:
              stream.put_data(chunk)

   Data keeps the format of the source; use :class:`~sdl3.AudioStream` to
   convert it. The first use starts SDL's audio subsystem, which stays up
   until :func:`~sdl3.quit`. Decoding releases the GIL, but samples are decoded
   one at a time, also from several threads. Errors raise
   :class:`~sdl3.SdlError`; a closed sample, or one older than ``quit()``,
   raises :class:`ValueError`.

   ``seek()`` support depends on the decoder, and has limits in SDL_sound 3.2.0.
   For MS-ADPCM WAV files it can fail, make a later read raise, or silently cut
   the audio short: decode those from the start. For tracker modules seeking is
   coarse, and the output after ``rewind()`` is not sample-exact.

.. py:module:: sdl3.gfx
   :synopsis: Shapes, surface rotation and a frame rate limiter via SDL3_gfx.

``sdl3.gfx`` (optional)
   Circles, ellipses, arcs, pies, rounded rectangles, polygons, Bezier curves
   and thick or antialiased lines on a :class:`~sdl3.Renderer`; rotated and
   scaled copies of a :class:`~sdl3.Surface`; and :class:`FPSManager`. Optional:
   requires a build with ``-DPYSDL3_WITH_GFX=ON`` (see :ref:`install-gfx`)::

      from sdl3 import gfx

      gfx.circle(renderer, 160, 120, 40, (255, 200, 0), aa=True)
      gfx.rounded_rect(renderer, (20, 20, 120, 60), radius=10, color=(255, 255, 255))
      gfx.polygon(renderer, [(10, 10), (80, 30), (50, 90)], (0, 200, 255), filled=True)
      rotated = gfx.rotozoom(surface, angle=45.0, zoom=1.5)

   The functions are listed in :doc:`functions`. They do not change
   ``renderer.draw_color`` or ``renderer.blend_mode``. Colors with an alpha below
   255 are blended.

   Coordinates must be within -16000..16000 and radii within 0..1000, because
   SDL3_gfx calculates with 32-bit integers that overflow beyond that. Other
   values raise ``ValueError``. SDL3_gfx can leave out the pixels at the ends of
   an arc, and translucent shapes can have a few pixels that are blended twice.
   The outline of a very flat antialiased ellipse extends past its ends, by about 1%
   of its length.
   Its text functions are not available; use :mod:`sdl3.ttf`.

   .. py:class:: FPSManager(target=60, max_dt=0.25, precise=True)

      Frame rate limiter: a :class:`sdl3.timer.Clock` whose ``target_fps`` is
      ``target``. The SDL3_gfx frame rate functions are not used.

      .. py:method:: delay()

         Sleep until the next frame is due and return the frame time in seconds,
         like :meth:`sdl3.timer.Clock.tick`.

``sdl3.system`` Android helpers and SDL_system.h coverage
---------------------------------------------------------

.. py:module:: sdl3.system
   :synopsis: Platform-specific SDL helpers.

The Android helpers wrap the ``SDL_system.h`` functions that only exist on
Android. Each one raises :class:`NotImplementedError` on other platforms. The
pointers they return are plain ``int`` values.

.. autofunction:: get_android_sdk_version

.. autofunction:: get_android_internal_storage_path

.. autofunction:: get_android_external_storage_path

.. autofunction:: get_android_external_storage_state

.. autofunction:: get_android_cache_path

.. autofunction:: send_android_back_button

.. autofunction:: get_android_jni_env

.. autofunction:: get_android_activity

The following ``SDL_system.h`` functions are deliberately not bound:

* Event-hook and callback APIs: ``SDL_SetWindowsMessageHook``,
  ``SDL_SetX11EventHook``, ``SDL_SetiOSAnimationCallback``. They run C
  callbacks on SDL's event thread, which cannot call into Python safely. The
  iOS lifecycle functions ``SDL_OnApplicationWill*`` and
  ``SDL_OnApplicationDidReceiveMemoryWarning`` exist only for apps that own
  their iOS event loop, so they are also left out.
* ``SDL_SetiOSEventPump``: a Swift/ObjC app integration concern, not a Python
  API. Use :mod:`sdl3.app` for the main loop.
* Windows-only ``SDL_GetDirect3D9AdapterIndex`` and ``SDL_GetDXGIOutputInfo``,
  and Linux-only ``SDL_SetLinuxThreadPriority`` and
  ``SDL_SetLinuxThreadPriorityAndPolicy``. Python code cannot target them
  portably.
* Android functions not covered by this section: ``SDL_RequestAndroidPermission``
  (takes a callback), ``SDL_ShowAndroidToast``, ``SDL_SendAndroidMessage``, and
  the ``SDL_IsChromebook`` / ``SDL_IsDeXMode`` / ``SDL_IsTablet`` /
  ``SDL_IsTV`` and ``SDL_GetSandbox`` queries. They are outside this change
  and can be added later.

Android JNI references
~~~~~~~~~~~~~~~~~~~~~~

``get_android_jni_env()`` returns a ``JNIEnv`` pointer that is valid only on
the thread that obtained it. ``get_android_activity()`` returns a JNI *global*
reference, not the local reference that ``SDL_GetAndroidActivity`` returns. A
local reference dies with the native frame of the thread that created it, and
an ``int`` cannot carry that lifetime. The caller owns the global reference and
must free it with ``DeleteGlobalRef``, or it leaks.

Implementation notes
--------------------

The native package initializer uses PEP 489 multi-phase initialization with
per-module state and declares ``Py_mod_gil = Py_MOD_GIL_NOT_USED`` on Python
3.13+ so the GIL stays disabled on free-threaded builds. See
:doc:`../architecture` for details.
