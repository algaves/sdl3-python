API reference
=============

The ``sdl3-python`` public API is exposed exclusively from the :mod:`sdl3` package
and its satellite submodules. The compiled C bindings are private
implementation details loaded as part of the package itself, not as a
separately importable extension module. Reference pages are organized by
category:

.. list-table::
   :header-rows: 1
   :widths: 22 78

   * - Category
     - Contents
   * - :doc:`reference/modules`
     - Package modules (:mod:`sdl3`, :mod:`sdl3.image`, :mod:`sdl3.ttf`,
       :mod:`sdl3.mixer`, :mod:`sdl3.net`, :mod:`sdl3.gpu`,
       :mod:`sdl3.shadercross`)
   * - :doc:`reference/classes`
     - Exceptions and resource types (:class:`~sdl3.SdlError`,
       :class:`~sdl3.Window`, :class:`~sdl3.Renderer`, :class:`~sdl3.Surface`,
       :class:`~sdl3.Texture`, :class:`~sdl3.Event`, :class:`~sdl3.AudioDevice`,
       :class:`~sdl3.Joystick`, :class:`~sdl3.Gamepad`, and satellite-module
       classes such as ``Font``, ``Mixer``, ``Track``, ``Server``, and
       ``Device``)
   * - :doc:`reference/functions`
     - Module-level functions grouped by subsystem (lifecycle, info & errors,
       events, input, and satellite modules: ``sdl3.image``, ``sdl3.ttf``,
       ``sdl3.mixer``, ``sdl3.net``, ``sdl3.gpu``, ``sdl3.shadercross``)
   * - :doc:`reference/constants`
     - ``INIT_*``, ``WINDOW_*``, ``EVENT_*``, ``AUDIO_*``, ``SDLK_*``, and
       satellite constants (``TTF_STYLE_*``, ``GPU_SHADERFORMAT_*``,
       ``GPUSHADERSTAGE_*``, ``SHADERCROSS_SHADERSTAGE_*``)

.. toctree::
   :maxdepth: 2
   :caption: Reference categories:

   reference/modules
   reference/classes
   reference/functions
   reference/constants
