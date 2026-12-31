Tutorials
=========

These step-by-step tutorials walk through building interactive programs with
``sdl3-python`` using only the core :mod:`sdl3` API. Each tutorial corresponds to a
runnable script in ``examples/``.

On machines without a display or audio device, run tutorial code with the
dummy SDL drivers:

.. code-block:: console

   SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy python your_script.py

.. toctree::
   :maxdepth: 2
   :caption: Tutorials:

   first_window
   events_and_input
   audio_playback
   building_pong
