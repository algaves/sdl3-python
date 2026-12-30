Installation
============

Requirements
------------

* Python 3.8 or newer (3.8.10 for Windows 7 — the last official CPython
  release supporting it).
* CMake >= 3.16 and a C11-capable compiler (GCC, Clang, or MSVC).
* Network access on the first build: SDL3 3.4.22 is fetched as a static
  library via CMake ``FetchContent``.

From source
-----------

.. code-block:: console

   pip install -e .

The ``setuptools`` custom ``build_ext`` runs CMake, which fetches and builds
SDL3 3.4.22 statically and links it into the ``sdl3._sdl3`` C extension. If
``Python.h`` is not installed on the system, the build automatically fetches
the matching CPython headers.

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
