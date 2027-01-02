Installation
============

Platform availability
---------------------

Precompiled wheels are published for **Windows** and **Linux aarch64 (ARM64)**.
On **Linux x86_64**, **Linux musl**, and **macOS**, ``pip`` automatically
builds the package from the source distribution (``sdist``):

=================== ================ ============================
Platform            Architecture     Distribution
=================== ================ ============================
Windows             x86 (32-bit)     Wheel (Python 3.8–3.15)
Windows             AMD64 (64-bit)   Wheel (Python 3.8–3.15)
Windows             ARM64            Wheel (Python 3.11–3.15)
Linux               aarch64 (ARM64)  Wheel (Python 3.10–3.15)
Linux               x86_64           Source (``sdist``)
Linux (musl)        All              Source (``sdist``)
Linux               armv7l           Experimental / source
macOS               All              Source (``sdist``)
Pyodide / Wasm      wasm32           Evolving (Python 3.10+)
=================== ================ ============================

.. code-block:: console

   pip install sdl3-python

Requirements (source builds)
----------------------------

* Python 3.8 or newer (3.8.10 for Windows 7 — the last official CPython
  release supporting it).
* CMake >= 3.16 and a C11-capable compiler (GCC, Clang, or MSVC).
* Network access on the first build: SDL3 3.4.22 and the default satellite
  libraries (SDL3_image 3.4.10, SDL3_ttf 3.2.2, SDL3_mixer 3.2.6, SDL3_net
  3.2.0) are fetched as static libraries via CMake ``FetchContent``.
* Development libraries for building the default satellite modules: libpng
  and FreeType (for SDL3_image and SDL3_ttf). By default SDL3_mixer is built
  with only built-in WAVE/AIFF/VOC/AU decoding, and SDL3_net has no external
  dependencies. See :ref:`install-codecs` for the opt-in codecs. The resulting extension links libpng and FreeType dynamically
  at runtime.

System dependencies for source builds
-------------------------------------

Install the compiler, CMake, and SDL3/satellite development headers before
running ``pip install``:

**Debian / Ubuntu:**

.. code-block:: console

   sudo apt-get update
   sudo apt-get install -y build-essential cmake \
     libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
     libxfixes-dev libxi-dev libxtst-dev libxkbcommon-dev libwayland-dev \
     wayland-protocols libegl1-mesa-dev libgl1-mesa-dev libgbm-dev libdrm-dev \
     libasound2-dev libpulse-dev libdbus-1-dev libpng-dev libfreetype-dev

**Fedora / RHEL:**

.. code-block:: console

   sudo dnf install -y gcc cmake \
     libX11-devel libXext-devel libXrandr-devel libXcursor-devel \
     libXfixes-devel libXi-devel libXtst-devel libxkbcommon-devel \
     wayland-devel wayland-protocols-devel \
     mesa-libEGL-devel mesa-libGL-devel mesa-libgbm-devel libdrm-devel \
     alsa-lib-devel pulseaudio-libs-devel dbus-devel \
     libpng-devel freetype-devel

**Alpine (musl):**

.. code-block:: console

   sudo apk add --no-cache build-base cmake \
     libx11-dev libxext-dev libxrandr-dev libxcursor-dev \
     libxfixes-dev libxi-dev libxtst-dev libxkbcommon-dev \
     wayland-dev wayland-protocols mesa-dev libdrm-dev \
     alsa-lib-dev pulseaudio-dev dbus-dev \
     libpng-dev freetype-dev

**macOS (Homebrew):**

.. code-block:: console

   brew install cmake libpng freetype

Installing from source with pip
-------------------------------

You can install from source either from the **source distribution (``sdist``)**
or directly from the **Git repository**.

**Option 1 — From the ``sdist`` (PyPI or release tarball):**

On Linux and macOS, ``pip`` automatically downloads and builds the ``sdist``
from PyPI:

.. code-block:: console

   pip install sdl3-python

To force building from the ``sdist`` on any platform (including Windows, or
when passing custom ``CMAKE_ARGS``):

.. code-block:: console

   pip install --no-binary sdl3-python sdl3-python

You can also install from a ``.tar.gz`` downloaded from the GitHub Release:

.. code-block:: console

   pip install sdl3-python-2026a3.tar.gz

**Option 2 — Directly from the Git repository:**

Install the latest ``main`` branch without cloning manually:

.. code-block:: console

   pip install git+https://github.com/algaves/sdl3-python.git

Or pin to a specific release tag (for example ``v2026a3``):

.. code-block:: console

   pip install git+https://github.com/algaves/sdl3-python.git@v2026a3

Or clone the repository for local development (editable install):

.. code-block:: console

   git clone https://github.com/algaves/sdl3-python.git
   cd sdl3-python
   pip install -e .

**Passing CMake options:**

With either option, pass CMake flags through ``CMAKE_ARGS`` (for example to
enable ``sdl3.shadercross``):

.. code-block:: console

   CMAKE_ARGS="-DPYSDL3_WITH_SHADERCROSS=ON" pip install --no-binary sdl3-python sdl3-python
   CMAKE_ARGS="-DPYSDL3_WITH_SHADERCROSS=ON" pip install git+https://github.com/algaves/sdl3-python.git@v2026a3

The ``scikit-build-core`` backend invokes CMake, which fetches and builds
SDL3 3.4.22 statically by default (or shared when ``-DPYSDL3_SHARED_SDL=ON``
is passed) and links it into the native :mod:`sdl3` package initializer
(``sdl3/__init__<EXT_SUFFIX>``). There is no separately importable C extension
module. If ``Python.h`` is not installed on the system, the build
automatically fetches the matching CPython headers.

Pyodide / WebAssembly (Python 3.10+)
------------------------------------

``sdl3-python`` includes experimental Emscripten/Pyodide build support
targeting **Python 3.10+** (Pyodide does not support Python 3.8 or 3.9).

* ``CMakeLists.txt`` enforces Python >= 3.10 when building under
  ``EMSCRIPTEN``, keeps ``SDL_STATIC ON``, enables position-independent code,
  and defaults ``PYSDL3_WITH_TTF``, ``PYSDL3_WITH_NET`` and
  ``PYSDL3_WITH_SHADERCROSS`` to ``OFF``.
* Single-threaded builds without Emscripten pthreads safely disable
  ``PYSDL3_LOCK`` in ``src/native/common.h``.
* In the browser, use a non-blocking loop (``await asyncio.sleep(1 / 60)`` or
  ``requestAnimationFrame``) instead of a blocking ``while running:`` loop so
  the tab remains responsive. See ``examples/web/pyodide_demo.html``.

Limitations
~~~~~~~~~~~

These raise :class:`NotImplementedError` on Emscripten:

* ``sdl3.app.run`` (SDL's main callbacks). Drive your own loop with
  ``await asyncio.sleep(...)`` instead.
* ``sdl3.ui`` message boxes, file dialogs and trays (``ui.tray_supported()``
  returns ``False``).
* ``sdl3.process``, ``sdl3.hidapi`` and ``sdl3.loadso``.

The build has no GPU backend (``sdl3.gpu.get_drivers()`` is empty), so
``sdl3.gpu.Device()`` raises :class:`SdlError`. Draw with ``sdl3.Renderer``.

Pyodide has no threads, which also means:

* ``sdl3.asyncio`` polls from the running event loop instead of a reaper thread.
* SDL error messages are cut at 127 bytes.
* Blocking calls such as ``time.sleep`` or ``wait_event`` freeze the page, and
  audio callbacks (recording included) cannot run while they do.

To build a ``wasm32`` wheel locally with the matching Emscripten SDK:

.. code-block:: console

   pip install pyodide-build cmake ninja
   CMAKE_ARGS="-DPYSDL3_WITH_NET=OFF -DPYSDL3_WITH_SHADERCROSS=OFF" \
     pyodide build --outdir dist .

Android (Termux & Pydroid 3)
----------------------------

Experimental Android support is developed on the ``feature/android-support``
branch (Python 3.13+ / PEP 738).

**Termux (building from source):**

.. code-block:: console

   pkg update && pkg upgrade
   pkg install python clang cmake ninja git libpng freetype
   pip install git+https://github.com/algaves/sdl3-python.git@feature/android-support

If ``freetype`` is not installed, disable ``sdl3.ttf``:

.. code-block:: console

   CMAKE_ARGS="-DPYSDL3_WITH_TTF=OFF" \
     pip install git+https://github.com/algaves/sdl3-python.git@feature/android-support

For headless tests inside Termux (without Termux:X11):

.. code-block:: console

   SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy python -m pytest tests/test_modules_smoke.py -v

**Pydroid 3:**

Pydroid 3 runs an embedded CPython runtime on ``arm64-v8a`` (and some
``armeabi-v7a`` devices). Precompiled Android wheels (``android_24_arm64_v8a``)
and ``sdl3.app`` / ``SDLActivity`` lifecycle notes are tracked in
``feature/android-support``. Desktop-only modules (``sdl3.process``,
``sdl3.ui`` tray/dialog, ``sdl3.metal``) are guarded safely on Android.

CMake build options
-------------------

The satellite bindings are controlled by ``-DPYSDL3_WITH_<NAME>=ON|OFF`` (pass
these via ``CMAKE_ARGS`` when installing):

============================ ========= =========================================
Option                       Default   Module
============================ ========= =========================================
``PYSDL3_SHARED_SDL``        ``OFF``   Build/bundle SDL3 as shared libraries (``SDL3.dll`` / ``libSDL3.so``) instead of static linking
``PYSDL3_WITH_IMAGE``        ``ON``    ``sdl3.image`` (SDL3_image)
``PYSDL3_WITH_TTF``          ``ON``    ``sdl3.ttf`` (SDL3_ttf)
``PYSDL3_WITH_MIXER``        ``ON``    ``sdl3.mixer`` (SDL3_mixer)
``PYSDL3_WITH_NET``          ``ON``    ``sdl3.net`` (SDL3_net; ``OFF`` on Emscripten)
``PYSDL3_WITH_SHADERCROSS``  ``OFF``   ``sdl3.shadercross`` (SDL_shadercross)
``PYSDL3_WITH_SOUND``        ``OFF``   ``sdl3.sound`` (SDL_sound, see :ref:`install-sound`)
``PYSDL3_WITH_GFX``          ``OFF``   ``sdl3.gfx`` (SDL3_gfx, a community port)
============================ ========= =========================================

Individual formats of SDL3_image, SDL3_mixer and SDL3_ttf have their own
options; see :ref:`install-codecs`.

``sdl3.shadercross`` is opt-in because SDL_shadercross has no release tags and
requires large vendored submodules (SPIRV-Cross, SPIRV-Tools, SPIRV-Headers,
and DXC). If a satellite module is not built, importing it or accessing it as
``sdl3.<module>`` raises an ``ImportError`` explaining how to rebuild.

.. _install-sound:

Building with ``sdl3.sound`` (optional)
---------------------------------------

.. code-block:: console

   CMAKE_ARGS="-DPYSDL3_WITH_SOUND=ON" pip install --no-binary sdl3-python sdl3-python

CMake 3.18 or newer downloads SDL_sound v3.2.0 (a pinned commit) on the first
build. No system libraries are needed.

The decoders are WAV, AIFF, AU, VOC, FLAC, Ogg Vorbis, MP3 and the ModPlug
tracker formats; they do not depend on the ``PYSDL3_MIXER_*`` options. Left out
of the build are MIDI (TiMidity is under the Artistic License, LGPL or GPL),
Shorten (written from the ``shorten`` codebase, whose license was not confirmed
to be permissive), headerless RAW and CoreAudio.

.. _install-codecs:

Optional codecs and text features
---------------------------------

The following options are all ``OFF`` by default, so published wheels do not
include these formats. Enable them in a source build:

========================= ================= =================================== ======================
Option                    Adds              Implementation                      System library
========================= ================= =================================== ======================
``PYSDL3_IMAGE_WEBP``     WEBP images       libwebp (with demux and mux)        Loaded at runtime
``PYSDL3_IMAGE_AVIF``     AVIF images       libavif >= 1.0                      Loaded at runtime
``PYSDL3_IMAGE_TIFF``     TIFF images       libtiff                             Loaded at runtime
``PYSDL3_IMAGE_JXL``      JPEG XL images    libjxl                              Loaded at runtime
``PYSDL3_MIXER_VORBIS``   Ogg Vorbis audio  stb_vorbis (built in)               None
``PYSDL3_MIXER_FLAC``     FLAC audio        dr_flac (built in)                  None
``PYSDL3_MIXER_MP3``      MP3 audio         dr_mp3 (built in)                   None
``PYSDL3_MIXER_OPUS``     Opus audio        opusfile (with libopus and libogg)  Loaded at runtime
``PYSDL3_TTF_HARFBUZZ``   Text shaping      HarfBuzz >= 2.3.1                   Linked
``PYSDL3_TTF_PLUTOSVG``   SVG color emoji   PlutoSVG and PlutoVG                Linked
========================= ================= =================================== ======================

Development packages for the external libraries:

.. code-block:: console

   # Debian / Ubuntu (PlutoSVG is only packaged by some releases)
   sudo apt-get install -y libwebp-dev libavif-dev libtiff-dev libjxl-dev \
     libopusfile-dev libharfbuzz-dev libplutosvg-dev

   # Fedora
   sudo dnf install -y libwebp-devel libavif-devel libtiff-devel libjxl-devel \
     opusfile-devel harfbuzz-devel plutosvg-devel

For example:

.. code-block:: console

   CMAKE_ARGS="-DPYSDL3_MIXER_MP3=ON -DPYSDL3_MIXER_VORBIS=ON -DPYSDL3_IMAGE_WEBP=ON" \
     pip install --no-binary sdl3-python sdl3-python

Notes:

* If a requested library is not found, the CMake configuration fails. It does
  not silently build without the format.
* Libraries marked *loaded at runtime* are opened by SDL3_image or SDL3_mixer
  when first needed, so they must also be installed on the machine that runs the
  extension. Wheel repair tools (``auditwheel``, ``delocate``) do not see them.
  To link them instead, add ``-DSDLIMAGE_DEPS_SHARED=OFF`` or
  ``-DSDLMIXER_DEPS_SHARED=OFF`` in a fresh build directory. With
  ``SDLIMAGE_DEPS_SHARED=OFF`` this also applies to libpng.
* Libraries marked *linked* are required to ``import sdl3`` at all.
* The libraries come from your system (or from a prefix given in
  ``CMAKE_PREFIX_PATH``); ``sdl3-python`` does not vendor or download them.
  Linking static archives may require listing their own dependencies by hand,
  and this is not tested.
* PlutoSVG installed outside the default system prefix also needs that prefix's
  headers and libraries passed explicitly:
  ``-DCMAKE_C_FLAGS=-I<prefix>/include`` and
  ``-DCMAKE_MODULE_LINKER_FLAGS=-L<prefix>/lib``.
* On macOS, SDL3_image loads TIFF through ImageIO, so ``PYSDL3_IMAGE_TIFF``
  does not need libtiff there.
* Set these through the ``PYSDL3_*`` options. The matching ``SDLIMAGE_*``,
  ``SDLMIXER_*`` and ``SDLTTF_*`` format switches are overwritten on every
  configure.

.. _install-shadercross:

Building with ``sdl3.shadercross`` (optional)
---------------------------------------------

``sdl3.shadercross`` is an optional satellite module. The default build leaves
it out, and ``import sdl3`` still works without it.

**Prerequisites**

* The source build requirements listed above (CMake >= 3.16, a C11 compiler).
* ``git`` and network access to ``github.com`` on the first build. The CMake
  configuration fetches SDL_shadercross with ``FetchContent`` from
  ``https://github.com/libsdl-org/SDL_shadercross.git`` (branch ``main``,
  shallow clone, submodules recursively). SDL_shadercross has no release tags,
  so the build does not pin a version.
* SDL_shadercross pulls in large submodules (SPIRV-Cross, SPIRV-Tools,
  SPIRV-Headers, and DXC), which is why the module is opt-in.

**Build steps**

The flag is a normal CMake option, so pass it through ``CMAKE_ARGS`` as
described in `Installing from source with pip`_. Use ``--no-binary`` so pip
builds from source instead of installing a precompiled wheel:

.. code-block:: console

   CMAKE_ARGS="-DPYSDL3_WITH_SHADERCROSS=ON" pip install --no-binary sdl3-python sdl3-python

To build from a local clone:

.. code-block:: console

   git clone https://github.com/algaves/sdl3-python.git
   cd sdl3-python
   CMAKE_ARGS="-DPYSDL3_WITH_SHADERCROSS=ON" pip install .

**Checking availability at runtime**

The module is present only if the build included it. Importing it in a
``try`` block is the check:

.. code-block:: python

   try:
       import sdl3.shadercross
   except ImportError:
       sdl3_shadercross = None  # built without PYSDL3_WITH_SHADERCROSS=ON
   else:
       sdl3_shadercross = sdl3.shadercross

.. _install-gfx:

Building with ``sdl3.gfx`` (optional)
-------------------------------------

``sdl3.gfx`` draws shapes and rotates surfaces with SDL3_gfx. That library is a
community port of SDL_gfx and not an official SDL project, so the module is only
built on request:

.. code-block:: console

   CMAKE_ARGS="-DPYSDL3_WITH_GFX=ON" pip install --no-binary sdl3-python sdl3-python

* It needs CMake >= 3.18, ``git`` and network access to ``github.com`` on the
  first build.
* The sources come from ``https://github.com/sabdul-khabir/SDL3_gfx`` at the
  fixed commit ``0bbee988bb0caa3e98a9d78c7a2d106925c8275a``. Only the drawing
  and rotozoom files are compiled, and they are linked statically. There are no
  further dependencies.
* SDL3_gfx is distributed under the zlib license, like SDL.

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
