Examples
========

Runnable example scripts live in ``examples/`` of the repository. They use
only the public ``sdl3`` API and take no command-line arguments; every example
runs until you close it.

Running them
------------

From the repository root, with py-sdl3 installed (or an editable/dev venv
active):

.. code-block:: console

   python examples/basics/hello_world.py
   python examples/games/pong.py

The examples deliberately do **not** set SDL drivers themselves. On machines
without a display or audio device, export the dummy drivers explicitly:

.. code-block:: console

   SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy python examples/basics/keyboard.py

Basics
------

``hello_world.py``
   A resizable window with a red square: ``init`` → ``Window`` → ``Renderer``
   → loop over ``poll_events()`` → ``present()``. Quit with Esc or the window
   close button.

``window_loop.py``
   The same minimal loop, structured for extension (stable frame pacing with
   ``time.sleep``, clean teardown via ``try/finally`` around ``sdl3.quit()``).

``keyboard.py``
   Input two ways: ``get_keyboard_state()`` returns the set of currently held
   ``SDLK_*`` keys for movement (WASD or arrows), while ``KEY_DOWN`` /
   ``KEY_UP`` events print key code, scancode, and modifiers. The window title
   shows how many keys are held.

``audio_tone.py``
   Audio without asset files: synthesizes a 440 Hz sine wave in Python, queues
   it into an ``AudioDevice`` in small chunks, and prints the negotiated
   device format/frequency/channel count. Plays for three seconds and exits.
   If no audio device exists it exits with a clear message instead of a
   traceback.

Games
-----

``pong.py``
   A complete, playable Pong built only on the core API — rectangles for the
   field, ball and paddles, and synthesized beeps generated at runtime. One
   player against a simple paddle AI, played to 7 points.

   ===== ==================================================
   Key   Action
   ===== ==================================================
   W/S   Move the paddle
   Space Serve / pause / resume; restart after game over
   R     Reset the match
   Esc   Quit
   ===== ==================================================

   Sound falls back silently when no audio device is available, and the game
   is resizable (logical 800×600 field scaled to the window).

Planned
-------

Examples for the optional satellite modules (``sdl3.image``, ``sdl3.ttf``,
``sdl3.mixer``, ``sdl3.net``, ``sdl3.gpu``, ``sdl3.shadercross``) ship
together with those modules; see ``examples/README.md`` for the intended
index.
