Installation
============

Requirements
------------

* Python 3.8 or newer (3.8.10 for Windows 7 — the last official CPython
  release supporting it).
* CMake >= 3.16 and a C11-capable compiler (GCC, Clang, or MSVC).
* Network access on the first build: SDL3 3.4.22 and the default satellite
  libraries (SDL3_image 3.4.10, SDL3_ttf 3.2.2, SDL3_mixer 3.2.6, SDL3_net
  3.2.0) are fetched as static libraries via CMake ``FetchContent``.
* Development libraries for building the default satellite modules: libpng
  and FreeType (for SDL3_image and SDL3_ttf; on Debian/Ubuntu
  ``libpng-dev libfreetype-dev``). SDL3_mixer is built with only built-in
  WAVE/AIFF/VOC/AU decoding, and SDL3_net has no external dependencies. The
  resulting extension links libpng and FreeType dynamically at runtime.

From source
-----------

.. code-block:: console

   pip install -e .

The ``setuptools`` custom ``build_ext`` runs CMake, which fetches and builds
SDL3 3.4.22 statically and links it into the native :mod:`sdl3` package
initializer (``sdl3/__init__<EXT_SUFFIX>``). There is no separately importable
C extension module. If ``Python.h`` is not installed on the system, the build
automatically fetches the matching CPython headers.

CMake build options
-------------------

The satellite bindings are controlled by ``-DPYSDL3_WITH_<NAME>=ON|OFF`` (pass
these via ``CMAKE_ARGS`` when installing):

============================ ========= =========================================
Option                       Default   Module
============================ ========= =========================================
``PYSDL3_WITH_IMAGE``        ``ON``    ``sdl3.image`` (SDL3_image)
``PYSDL3_WITH_TTF``          ``ON``    ``sdl3.ttf`` (SDL3_ttf)
``PYSDL3_WITH_MIXER``        ``ON``    ``sdl3.mixer`` (SDL3_mixer)
``PYSDL3_WITH_NET``          ``ON``    ``sdl3.net`` (SDL3_net)
``PYSDL3_WITH_SHADERCROSS``  ``OFF``   ``sdl3.shadercross`` (SDL_shadercross)
============================ ========= =========================================

``sdl3.shadercross`` is opt-in because SDL_shadercross has no release tags and
requires large vendored submodules (SPIRV-Cross, SPIRV-Tools, SPIRV-Headers,
and DXC). If a satellite module is not built, importing it or accessing it as
``sdl3.<module>`` raises an ``ImportError`` explaining how to rebuild.

Extras
------

.. code-block:: console

   pip install -e ".[dev]"     # test and type-checking tools
   pip install -e ".[docs]"    # Sphinx 9.2 + sphinx-rtd-theme 3.1.1

The ``docs`` extra requires a modern Python (>= 3.13); a common setup is a
separate venv for it:

.. code-block:: console

   uv venv --python 3.15 .venv-docs
   uv pip install --python .venv-docs/bin/python -e ".[docs]"
   make -C docs html        # static build into docs/_build/html
   make -C docs livehtml    # live server at http://127.0.0.1:8000

Headless testing
----------------

On machines without a display or audio device, set the SDL drivers before
importing ``sdl3``:

.. code-block:: console

   export SDL_VIDEODRIVER=dummy
   export SDL_AUDIODRIVER=dummy

``sdl3.init()`` initializes the video subsystem only. Requesting audio is
deliberately opt-in because ``SDL_Init(SDL_INIT_AUDIO)`` can block for a long
time on hosts that advertise an audio server (PipeWire or PulseAudio) but have
no usable device; call ``sdl3.init_subsystem(sdl3.INIT_AUDIO)`` when you need it.
