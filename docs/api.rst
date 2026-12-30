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
:func:`sdl3.poll_events`, :func:`sdl3.wait_event`, :func:`sdl3.pump_events`,
:func:`sdl3.get_joysticks`, and :func:`sdl3.get_gamepads`.

Classes include :class:`sdl3.SdlError`, :class:`sdl3.Event`,
:class:`sdl3.Window`, :class:`sdl3.Renderer`, :class:`sdl3.AudioDevice`,
:class:`sdl3.Joystick`, and :class:`sdl3.Gamepad`.

Constants follow SDL3 naming without the ``SDL_`` prefix: ``INIT_*``,
``WINDOW_*``, ``EVENT_*``, and ``AUDIO_*``. Key codes use the SDL3 ``SDLK_*``
names directly (for example ``SDLK_ESCAPE``).

All attributes are exposed as Python properties: writable properties include
``Window.title``, ``Window.size``, ``Window.position``, and
``Renderer.draw_color`` (an ``(r, g, b, a)`` tuple whose setter also accepts
three components). ``AudioDevice.frequency``, ``AudioDevice.format``,
``AudioDevice.channels``, ``Joystick.axes``, ``Joystick.buttons``,
``Gamepad.axes``, and ``Gamepad.buttons`` are read-only; the joystick and
gamepad sequences fetch live values on every access. ``poll_events()`` returns
an iterator over the pending events.
