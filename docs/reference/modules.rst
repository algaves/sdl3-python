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
  ``sdl3.haptic`` (``get_ids``, ``Haptic`` rumble).
* **Lifecycle, System & UI**: ``sdl3.app`` (``AppResult``, ``run``, ``App``
  over ``SDL_EnterAppMainCallbacks``), ``sdl3.timer`` (ticks, perf counters,
  delays, ``SDL_time``), ``sdl3.system`` (clipboard, hints, log, power, locale,
  cpuinfo, misc), ``sdl3.ui`` (``message_box``, platform tray guards).
* **I/O & Storage**: ``sdl3.properties`` (``MutableMapping`` over
  ``SDL_PropertiesID``), ``sdl3.filesystem`` (``Path``-native queries/ops),
  ``sdl3.storage`` (``Storage`` containers), ``sdl3.process`` (desktop
  subprocess wrapper).
* **Media & Graphics**: ``sdl3.rect`` (``Point``, ``FPoint``, ``Rect``,
  ``FRect``), ``sdl3.blendmode`` (``BlendMode``, ``compose``),
  ``sdl3.camera`` (``CameraPosition``, ``Camera``), ``sdl3.vulkan``,
  ``sdl3.metal`` (macOS/iOS), ``sdl3.gl`` (``GLContext`` and attributes).
* **Low-level & Sync**: ``sdl3.guid`` (``GUID``), ``sdl3.hidapi``
  (``HidDevice``), ``sdl3.loadso`` (``SharedObject``), ``sdl3.thread``
  (``Mutex``, ``AtomicInt``, ``ThreadPriority``).

Satellite modules
-----------------

Optional binding surfaces ship as Python wrapper submodules on top of the same
native package implementation. Each is compiled in when the matching CMake
option is enabled (``PYSDL3_WITH_IMAGE``, ``PYSDL3_WITH_TTF``,
``PYSDL3_WITH_MIXER``, ``PYSDL3_WITH_NET`` default to ``ON``;
``PYSDL3_WITH_SHADERCROSS`` defaults to ``OFF``). When a module is not built,
importing ``sdl3.<module>`` or accessing it as ``sdl3.<module>`` raises an
``ImportError`` with a message explaining how to rebuild.

.. py:module:: sdl3.image
   :synopsis: Image loading and PNG saving via SDL3_image.

``sdl3.image``
   ``load(path)`` → :class:`~sdl3.Surface`, ``save_png(surface, path)``, and
   ``load_texture(renderer, path)`` → :class:`~sdl3.Texture`. The default build
   supports PNG, JPEG, SVG, and GIF (with system libpng).

.. py:module:: sdl3.ttf
   :synopsis: TrueType font loading and text rendering via SDL3_ttf.

``sdl3.ttf``
   :class:`Font` (``path``, ``size``), ``size`` and ``style`` properties,
   ``measure(text)``, and ``render_text(text, color=None)`` →
   :class:`~sdl3.Surface`. ``TTF_STYLE_*`` constants are re-exported.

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

Implementation notes
--------------------

The native package initializer uses PEP 489 multi-phase initialization with
per-module state and declares ``Py_mod_gil = Py_MOD_GIL_NOT_USED`` on Python
3.13+ so the GIL stays disabled on free-threaded builds. See
:doc:`../architecture` for details.
