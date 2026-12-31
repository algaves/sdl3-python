Examples
========

Runnable example scripts live in ``examples/`` of the repository. They use
only the public ``sdl3`` API and take no command-line arguments. Interactive
examples run until you close them; the audio, network, GPU, and shader
examples finish on their own. Examples that need an optional module report a
clear message and exit when that module is not available in the current
build.

Running them
------------

From the repository root, with sdl3-python installed (or an editable/dev venv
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

``textures.py``
   Loads PNG, JPEG, SVG, and GIF files with ``sdl3.image``, converts each
   ``Surface`` to a ``Texture``, and draws them side by side.

``sprites.py``
   Animates a 4-frame sprite atlas loaded with ``sdl3.image.load_texture``,
   bouncing across the window while advancing ``draw_texture`` source rects.

``text.py``
   Uses ``sdl3.ttf`` to open a ``Font``, query ``measure()``, change size and
   style, render a blended text ``Surface``, and draw it as a ``Texture``.

``mixer_playback.py``
   Plays the bundled WAV with ``sdl3.mixer``: ``Mixer`` format, predecoded
   ``Audio`` clip, play/pause/resume/fade/stop on a ``Track``, gain changes,
   looping, and a custom output format.

``net_echo_server.py`` / ``net_echo_client.py``
   A paired TCP exchange over ``sdl3.net`` — ``Server(port)``, ``accept()``,
   ``connect()``, ``send()`` and ``recv()`` with timeouts. Set
   ``PYSDL3_NET_PORT`` to use another port; start the server before the client.

``net_datagram.py``
   UDP send/receive with two ``DatagramSocket`` objects, printing the payload
   and sender address. Override the receiver port with ``PYSDL3_NET_UDP_PORT``.

``gpu_device.py``
   Lists ``sdl3.gpu`` drivers and shader-format support, creates a ``Device``,
   claims a hidden ``Window``, and queries its swapchain format. Prints a clear
   message when no GPU backend is usable.

``shaders.py``
   Uses ``sdl3.shadercross`` to compile the bundled HLSL vertex/fragment
   shaders to SPIR-V, reflects their metadata, and creates ``sdl3.gpu.Shader``
   objects when a GPU device is available. Prints a clear message when
   ``sdl3.shadercross`` was not built.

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

Assets
------

``examples/assets/`` contains the small files used by the module examples:
procedurally generated PNG/JPEG/GIF/SVG images, a synthesized WAV tone, HLSL
shaders, and Noto Sans Regular (SIL OFL 1.1). Sources, licenses, and SHA-256
checksums are recorded in ``examples/assets/CREDITS.md``; the core examples do
not require any assets.
