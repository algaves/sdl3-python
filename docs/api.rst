API reference
=============

All public symbols are exposed from the ``sdl3`` package by the C extension
``sdl3._sdl3``. C module functions and methods carry docstrings, so autodoc
generates their signatures and descriptions directly from the extension.

.. automodule:: sdl3
   :members:
   :undoc-members:
   :show-inheritance:

Module functions include :func:`sdl3.init`, :func:`sdl3.quit`,
:func:`sdl3.get_version`, :func:`sdl3.get_platform`, :func:`sdl3.poll_event`,
:func:`sdl3.wait_event`, :func:`sdl3.pump_events`, :func:`sdl3.get_joysticks`,
and :func:`sdl3.get_gamepads`.

Classes include :class:`sdl3.SdlError`, :class:`sdl3.Event`,
:class:`sdl3.Window`, :class:`sdl3.Renderer`, :class:`sdl3.AudioDevice`,
:class:`sdl3.Joystick`, and :class:`sdl3.Gamepad`.

Constants follow SDL3 naming without the ``SDL_`` prefix: ``INIT_*``,
``WINDOW_*``, ``EVENT_*``, and ``AUDIO_*``.
