SDL3 for Python
===============

``sdl3-python`` provides Python 3.8+ bindings for SDL 3.4.22. The API follows SDL3
closely: functions, classes, and constants keep their SDL names (with the
``SDL_`` prefix removed), and errors raise :class:`sdl3.SdlError`.

Highlights
----------

* **One package, no DLL wrangling** — SDL3 3.4.22 is fetched and linked
  statically by CMake during installation.
* **Pythonic surface** — context managers, properties, an event iterator
  (``poll_events()``), ``get_keyboard_state()`` returning a set of keys.
* **Wide version support** — one code base from CPython 3.8 (including
  Windows 7) through free-threaded 3.14t/3.15t, with the GIL left disabled.
* **Satellite modules** — optional bindings for SDL3_image, SDL3_ttf,
  SDL3_mixer, SDL3_net, SDL3_gpu, and opt-in SDL_shadercross, SDL_sound and
  SDL3_gfx (``sdl3.image``, ``sdl3.ttf``, ``sdl3.mixer``, ``sdl3.net``,
  ``sdl3.gpu``, ``sdl3.shadercross``, ``sdl3.sound``, ``sdl3.gfx``).
* **Batteries included** — runnable examples for every module plus a complete
  playable Pong example using only the core API.

.. toctree::
   :maxdepth: 2
   :caption: Contents:

   install
   quickstart
   tutorials/index
   examples
   numpy
   architecture
   api
   roadmap
   development

Indices and searches
--------------------

* :ref:`genindex`
* :ref:`modindex`
* :ref:`search`
