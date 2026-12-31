Building a game (Pong)
======================

``examples/games/pong.py`` puts together everything from the previous tutorials
into a complete playable Pong game using only the core :mod:`sdl3` API.

Run it from the repository root:

.. code-block:: console

   python examples/games/pong.py

Key patterns used in Pong
-------------------------

Graceful audio fallback
^^^^^^^^^^^^^^^^^^^^^^^

The ``Beeper`` helper wraps :class:`sdl3.AudioDevice` and ignores
:class:`sdl3.SdlError` / ``ValueError`` so the game stays playable on machines
without audio:

.. code-block:: python

   try:
       self.device = sdl3.AudioDevice(
           freq=44100, format=sdl3.AUDIO_S16SYS, channels=2
       )
   except (sdl3.SdlError, ValueError):
       self.device = None

Fixed-timestep physics loop
^^^^^^^^^^^^^^^^^^^^^^^^^^^

Instead of updating ball positions with a variable ``dt``, the game accumulates
elapsed frame time (clamped to ``0.05`` seconds) and steps physics in fixed
``1 / 120`` second increments:

.. code-block:: python

   now = time.perf_counter()
   dt = min(now - previous, 0.05)
   previous = now
   accumulator += dt
   while accumulator >= PHYSICS_STEP:
       step_physics(state, PHYSICS_STEP, beeper, TARGET_SCORE)
       accumulator -= PHYSICS_STEP

This keeps collision checks and ball speed consistent across fast and slow
displays.

Logical coordinates for resizing
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

All simulation state lives in an 800 × 600 logical coordinate space. Each frame
queries :attr:`window.size <sdl3.Window.size>` and passes scale factors
``sx = width / FIELD_W`` and ``sy = height / FIELD_H`` into the renderer, so
resizing the window scales the whole court cleanly.

Asset-free score rendering
^^^^^^^^^^^^^^^^^^^^^^^^^^

Because core ``sdl3-python`` has no font renderer, digits ``0``–``9`` are encoded
as 3 × 5 grids of ``"1"``/``"0"`` strings and drawn with
:meth:`Renderer.fill_rect() <sdl3.Renderer.fill_rect>`.

Controls
^^^^^^^^

===== ===================================================
Key   Action
===== ===================================================
W / S Move the left paddle
Space Serve, pause/resume, or restart after game over
R     Reset the match
Esc   Quit
===== ===================================================

State transitions are handled on :data:`sdl3.EVENT_KEY_DOWN`, while smooth
paddle movement reads ``SDLK_W`` and ``SDLK_S`` from
:func:`sdl3.get_keyboard_state`.

Where to go next
----------------

Explore the full :doc:`../api` reference for every module, class, function, and
constant exposed by ``sdl3-python``.
