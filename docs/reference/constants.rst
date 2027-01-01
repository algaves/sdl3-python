Constants
=========

.. currentmodule:: sdl3

Constants follow SDL3 naming without the ``SDL_`` prefix (key codes use
``K_*``, mapped from SDL3's ``SDLK_*``).

Subsystem initialization (``INIT_*``)
-------------------------------------

Bit flags passed to :func:`init`, :func:`init_subsystem`,
:func:`quit_subsystem`, and :func:`was_init`.

.. data:: INIT_AUDIO

   Audio subsystem.

.. data:: INIT_CAMERA

   Camera subsystem.

.. data:: INIT_EVENTS

   Events subsystem (automatically implied by video/joystick/gamepad/sensor).

.. data:: INIT_GAMEPAD

   Gamepad subsystem (implies :data:`INIT_JOYSTICK`).

.. data:: INIT_HAPTIC

   Haptic (force feedback) subsystem.

.. data:: INIT_JOYSTICK

   Joystick subsystem.

.. data:: INIT_SENSOR

   Sensor subsystem.

.. data:: INIT_VIDEO

   Video subsystem (default flag for :func:`init`).

Window flags (``WINDOW_*``)
---------------------------

Bit flags passed to :class:`Window` and returned by :attr:`Window.flags`.

.. data:: WINDOW_ALWAYS_ON_TOP

   Window stays above other windows.

.. data:: WINDOW_BORDERLESS

   Window has no window decoration.

.. data:: WINDOW_FULLSCREEN

   Window is in fullscreen mode.

.. data:: WINDOW_HIDDEN

   Window is not visible.

.. data:: WINDOW_MAXIMIZED

   Window is maximized.

.. data:: WINDOW_METAL

   Window is usable with a Metal view.

.. data:: WINDOW_MINIMIZED

   Window is minimized.

.. data:: WINDOW_OPENGL

   Window is usable with an OpenGL context.

.. data:: WINDOW_RESIZABLE

   Window can be resized by the user.

.. data:: WINDOW_VULKAN

   Window is usable with a Vulkan surface.

Event types (``EVENT_*``)
-------------------------

Values reported by :attr:`Event.type`.

.. data:: EVENT_QUIT

   User-requested quit (for example closing the last window).

.. data:: EVENT_KEY_DOWN

   Key pressed.

.. data:: EVENT_KEY_UP

   Key released.

.. data:: EVENT_MOUSE_MOTION

   Mouse moved.

.. data:: EVENT_MOUSE_BUTTON_DOWN

   Mouse button pressed.

.. data:: EVENT_MOUSE_BUTTON_UP

   Mouse button released.

.. data:: EVENT_JOYSTICK_ADDED

   A joystick device was connected.

.. data:: EVENT_JOYSTICK_REMOVED

   A joystick device was disconnected.

.. data:: EVENT_GAMEPAD_ADDED

   A gamepad device was connected.

.. data:: EVENT_GAMEPAD_REMOVED

   A gamepad device was disconnected.

Audio formats (``AUDIO_*``)
---------------------------

Sample formats passed to :class:`AudioDevice` and reported by
:attr:`AudioDevice.format`.

.. data:: AUDIO_U8

   Unsigned 8-bit samples.

.. data:: AUDIO_S8

   Signed 8-bit samples.

.. data:: AUDIO_S16LSB

   Signed 16-bit little-endian samples.

.. data:: AUDIO_S16MSB

   Signed 16-bit big-endian samples.

.. data:: AUDIO_S16SYS

   Signed 16-bit samples in native byte order (default for :class:`AudioDevice`).

.. data:: AUDIO_S32SYS

   Signed 32-bit samples in native byte order.

.. data:: AUDIO_F32SYS

   32-bit floating-point samples in native byte order.

SDL3 audio formats (``SDL_AUDIO_*``)
------------------------------------

Native SDL3 ``SDL_AudioFormat`` constants exported alongside ``AUDIO_*``.

.. data:: SDL_AUDIO_UNKNOWN
.. data:: SDL_AUDIO_U8
.. data:: SDL_AUDIO_S8
.. data:: SDL_AUDIO_S16LE
.. data:: SDL_AUDIO_S16BE
.. data:: SDL_AUDIO_S16
.. data:: SDL_AUDIO_S32LE
.. data:: SDL_AUDIO_S32BE
.. data:: SDL_AUDIO_S32
.. data:: SDL_AUDIO_F32LE
.. data:: SDL_AUDIO_F32BE
.. data:: SDL_AUDIO_F32

Key codes (``K_*``)
-------------------

:mod:`sdl3` exports 257 ``K_*`` virtual key code constants matching SDL3's
key codes. They are compared against :attr:`Event.key` and checked for
membership in the set returned by :func:`get_keyboard_state`.

Letters and digits
^^^^^^^^^^^^^^^^^^

``K_A`` – ``K_Z``, ``K_0`` – ``K_9``, ``K_UNKNOWN``

Function keys
^^^^^^^^^^^^^

``K_F1`` – ``K_F24``

Navigation and editing
^^^^^^^^^^^^^^^^^^^^^^

``K_UP``, ``K_DOWN``, ``K_LEFT``, ``K_RIGHT``,
``K_HOME``, ``K_END``, ``K_PAGEUP``, ``K_PAGEDOWN``,
``K_INSERT``, ``K_DELETE``, ``K_BACKSPACE``,
``K_RETURN``, ``K_RETURN2``, ``K_ESCAPE``, ``K_SPACE``,
``K_TAB``, ``K_LEFT_TAB``, ``K_CLEAR``, ``K_PRIOR``,
``K_PAUSE``, ``K_PRINTSCREEN``, ``K_SCROLLLOCK``,
``K_NUMLOCKCLEAR``, ``K_CAPSLOCK``

Modifiers
^^^^^^^^^

``K_LSHIFT``, ``K_RSHIFT``, ``K_LCTRL``, ``K_RCTRL``,
``K_LALT``, ``K_RALT``, ``K_LGUI``, ``K_RGUI``,
``K_LMETA``, ``K_RMETA``, ``K_LHYPER``, ``K_RHYPER``,
``K_LEVEL5_SHIFT``, ``K_MODE``, ``K_MULTI_KEY_COMPOSE``

Punctuation and symbols
^^^^^^^^^^^^^^^^^^^^^^^

``K_EXCLAIM``, ``K_DBLAPOSTROPHE``, ``K_HASH``, ``K_DOLLAR``,
``K_PERCENT``, ``K_AMPERSAND``, ``K_APOSTROPHE``,
``K_LEFTPAREN``, ``K_RIGHTPAREN``, ``K_ASTERISK``, ``K_PLUS``,
``K_COMMA``, ``K_MINUS``, ``K_PERIOD``, ``K_SLASH``,
``K_COLON``, ``K_SEMICOLON``, ``K_LESS``, ``K_EQUALS``,
``K_GREATER``, ``K_QUESTION``, ``K_AT``, ``K_LEFTBRACKET``,
``K_BACKSLASH``, ``K_RIGHTBRACKET``, ``K_CARET``, ``K_UNDERSCORE``,
``K_GRAVE``, ``K_LEFTBRACE``, ``K_PIPE``, ``K_RIGHTBRACE``,
``K_TILDE``, ``K_PLUSMINUS``, ``K_DECIMALSEPARATOR``,
``K_THOUSANDSSEPARATOR``, ``K_CURRENCYUNIT``, ``K_CURRENCYSUBUNIT``,
``K_SEPARATOR``

Keypad
^^^^^^

``K_KP_0`` – ``K_KP_9``, ``K_KP_00``, ``K_KP_000``,
``K_KP_A`` – ``K_KP_F``, ``K_KP_AMPERSAND``, ``K_KP_AT``,
``K_KP_BACKSPACE``, ``K_KP_BINARY``, ``K_KP_CLEAR``,
``K_KP_CLEARENTRY``, ``K_KP_COLON``, ``K_KP_COMMA``,
``K_KP_DBLAMPERSAND``, ``K_KP_DBLVERTICALBAR``, ``K_KP_DECIMAL``,
``K_KP_DIVIDE``, ``K_KP_ENTER``, ``K_KP_EQUALS``,
``K_KP_EQUALSAS400``, ``K_KP_EXCLAM``, ``K_KP_GREATER``,
``K_KP_HASH``, ``K_KP_HEXADECIMAL``, ``K_KP_LEFTBRACE``,
``K_KP_LEFTPAREN``, ``K_KP_LESS``, ``K_KP_MEMADD``,
``K_KP_MEMCLEAR``, ``K_KP_MEMDIVIDE``, ``K_KP_MEMMULTIPLY``,
``K_KP_MEMRECALL``, ``K_KP_MEMSTORE``, ``K_KP_MEMSUBTRACT``,
``K_KP_MINUS``, ``K_KP_MULTIPLY``, ``K_KP_OCTAL``,
``K_KP_PERCENT``, ``K_KP_PERIOD``, ``K_KP_PLUS``,
``K_KP_PLUSMINUS``, ``K_KP_POWER``, ``K_KP_RIGHTBRACE``,
``K_KP_RIGHTPAREN``, ``K_KP_SPACE``, ``K_KP_TAB``,
``K_KP_VERTICALBAR``, ``K_KP_XOR``

Media and system
^^^^^^^^^^^^^^^^

``K_MEDIA_PLAY``, ``K_MEDIA_PAUSE``, ``K_MEDIA_PLAY_PAUSE``,
``K_MEDIA_STOP``, ``K_MEDIA_NEXT_TRACK``, ``K_MEDIA_PREVIOUS_TRACK``,
``K_MEDIA_FAST_FORWARD``, ``K_MEDIA_REWIND``, ``K_MEDIA_RECORD``,
``K_MEDIA_EJECT``, ``K_MEDIA_SELECT``, ``K_MUTE``,
``K_VOLUMEDOWN``, ``K_VOLUMEUP``, ``K_CHANNEL_INCREMENT``,
``K_CHANNEL_DECREMENT``, ``K_POWER``, ``K_SLEEP``, ``K_WAKE``

Application control and misc
^^^^^^^^^^^^^^^^^^^^^^^^^^^^

``K_AC_BACK``, ``K_AC_BOOKMARKS``, ``K_AC_CLOSE``, ``K_AC_EXIT``,
``K_AC_FORWARD``, ``K_AC_HOME``, ``K_AC_NEW``, ``K_AC_OPEN``,
``K_AC_PRINT``, ``K_AC_PROPERTIES``, ``K_AC_REFRESH``,
``K_AC_SAVE``, ``K_AC_SEARCH``, ``K_AC_STOP``, ``K_AGAIN``,
``K_ALTERASE``, ``K_APPLICATION``, ``K_CALL``, ``K_CANCEL``,
``K_CLEARAGAIN``, ``K_COPY``, ``K_CRSEL``, ``K_CUT``,
``K_ENDCALL``, ``K_EXECUTE``, ``K_EXSEL``, ``K_FIND``,
``K_FRONT``, ``K_HELP``, ``K_MENU``, ``K_OPER``, ``K_OUT``,
``K_PASTE``, ``K_SELECT``, ``K_SOFTLEFT``, ``K_SOFTRIGHT``,
``K_STOP``, ``K_SYSREQ``, ``K_UNDO``

Satellite-module constants
--------------------------

``sdl3.ttf``
   ``TTF_STYLE_NORMAL``, ``TTF_STYLE_BOLD``, ``TTF_STYLE_ITALIC``,
   ``TTF_STYLE_UNDERLINE``, ``TTF_STYLE_STRIKETHROUGH``.

``sdl3.gpu``
   ``GPU_SHADERFORMAT_SPIRV``, ``GPU_SHADERFORMAT_DXBC``,
   ``GPU_SHADERFORMAT_DXIL``, ``GPU_SHADERFORMAT_MSL``,
   ``GPU_SHADERFORMAT_METALLIB``, ``GPUSHADERSTAGE_VERTEX``,
   ``GPUSHADERSTAGE_FRAGMENT``.

``sdl3.shadercross``
   ``SHADERCROSS_SHADERSTAGE_VERTEX``, ``SHADERCROSS_SHADERSTAGE_FRAGMENT``,
   ``SHADERCROSS_SHADERSTAGE_COMPUTE``.
