Constants
=========

.. currentmodule:: sdl3

Constants follow SDL3 naming without the ``SDL_`` prefix, except key codes,
which keep their ``SDLK_*`` names directly.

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

Key codes (``SDLK_*``)
----------------------

:mod:`sdl3` exports 257 ``SDLK_*`` virtual key code constants matching SDL3's
key codes. They are compared against :attr:`Event.key` and checked for
membership in the set returned by :func:`get_keyboard_state`.

Letters and digits
^^^^^^^^^^^^^^^^^^

``SDLK_A`` – ``SDLK_Z``, ``SDLK_0`` – ``SDLK_9``, ``SDLK_UNKNOWN``

Function keys
^^^^^^^^^^^^^

``SDLK_F1`` – ``SDLK_F24``

Navigation and editing
^^^^^^^^^^^^^^^^^^^^^^

``SDLK_UP``, ``SDLK_DOWN``, ``SDLK_LEFT``, ``SDLK_RIGHT``,
``SDLK_HOME``, ``SDLK_END``, ``SDLK_PAGEUP``, ``SDLK_PAGEDOWN``,
``SDLK_INSERT``, ``SDLK_DELETE``, ``SDLK_BACKSPACE``,
``SDLK_RETURN``, ``SDLK_RETURN2``, ``SDLK_ESCAPE``, ``SDLK_SPACE``,
``SDLK_TAB``, ``SDLK_LEFT_TAB``, ``SDLK_CLEAR``, ``SDLK_PRIOR``,
``SDLK_PAUSE``, ``SDLK_PRINTSCREEN``, ``SDLK_SCROLLLOCK``,
``SDLK_NUMLOCKCLEAR``, ``SDLK_CAPSLOCK``

Modifiers
^^^^^^^^^

``SDLK_LSHIFT``, ``SDLK_RSHIFT``, ``SDLK_LCTRL``, ``SDLK_RCTRL``,
``SDLK_LALT``, ``SDLK_RALT``, ``SDLK_LGUI``, ``SDLK_RGUI``,
``SDLK_LMETA``, ``SDLK_RMETA``, ``SDLK_LHYPER``, ``SDLK_RHYPER``,
``SDLK_LEVEL5_SHIFT``, ``SDLK_MODE``, ``SDLK_MULTI_KEY_COMPOSE``

Punctuation and symbols
^^^^^^^^^^^^^^^^^^^^^^^

``SDLK_EXCLAIM``, ``SDLK_DBLAPOSTROPHE``, ``SDLK_HASH``, ``SDLK_DOLLAR``,
``SDLK_PERCENT``, ``SDLK_AMPERSAND``, ``SDLK_APOSTROPHE``,
``SDLK_LEFTPAREN``, ``SDLK_RIGHTPAREN``, ``SDLK_ASTERISK``, ``SDLK_PLUS``,
``SDLK_COMMA``, ``SDLK_MINUS``, ``SDLK_PERIOD``, ``SDLK_SLASH``,
``SDLK_COLON``, ``SDLK_SEMICOLON``, ``SDLK_LESS``, ``SDLK_EQUALS``,
``SDLK_GREATER``, ``SDLK_QUESTION``, ``SDLK_AT``, ``SDLK_LEFTBRACKET``,
``SDLK_BACKSLASH``, ``SDLK_RIGHTBRACKET``, ``SDLK_CARET``, ``SDLK_UNDERSCORE``,
``SDLK_GRAVE``, ``SDLK_LEFTBRACE``, ``SDLK_PIPE``, ``SDLK_RIGHTBRACE``,
``SDLK_TILDE``, ``SDLK_PLUSMINUS``, ``SDLK_DECIMALSEPARATOR``,
``SDLK_THOUSANDSSEPARATOR``, ``SDLK_CURRENCYUNIT``, ``SDLK_CURRENCYSUBUNIT``,
``SDLK_SEPARATOR``

Keypad
^^^^^^

``SDLK_KP_0`` – ``SDLK_KP_9``, ``SDLK_KP_00``, ``SDLK_KP_000``,
``SDLK_KP_A`` – ``SDLK_KP_F``, ``SDLK_KP_AMPERSAND``, ``SDLK_KP_AT``,
``SDLK_KP_BACKSPACE``, ``SDLK_KP_BINARY``, ``SDLK_KP_CLEAR``,
``SDLK_KP_CLEARENTRY``, ``SDLK_KP_COLON``, ``SDLK_KP_COMMA``,
``SDLK_KP_DBLAMPERSAND``, ``SDLK_KP_DBLVERTICALBAR``, ``SDLK_KP_DECIMAL``,
``SDLK_KP_DIVIDE``, ``SDLK_KP_ENTER``, ``SDLK_KP_EQUALS``,
``SDLK_KP_EQUALSAS400``, ``SDLK_KP_EXCLAM``, ``SDLK_KP_GREATER``,
``SDLK_KP_HASH``, ``SDLK_KP_HEXADECIMAL``, ``SDLK_KP_LEFTBRACE``,
``SDLK_KP_LEFTPAREN``, ``SDLK_KP_LESS``, ``SDLK_KP_MEMADD``,
``SDLK_KP_MEMCLEAR``, ``SDLK_KP_MEMDIVIDE``, ``SDLK_KP_MEMMULTIPLY``,
``SDLK_KP_MEMRECALL``, ``SDLK_KP_MEMSTORE``, ``SDLK_KP_MEMSUBTRACT``,
``SDLK_KP_MINUS``, ``SDLK_KP_MULTIPLY``, ``SDLK_KP_OCTAL``,
``SDLK_KP_PERCENT``, ``SDLK_KP_PERIOD``, ``SDLK_KP_PLUS``,
``SDLK_KP_PLUSMINUS``, ``SDLK_KP_POWER``, ``SDLK_KP_RIGHTBRACE``,
``SDLK_KP_RIGHTPAREN``, ``SDLK_KP_SPACE``, ``SDLK_KP_TAB``,
``SDLK_KP_VERTICALBAR``, ``SDLK_KP_XOR``

Media and system
^^^^^^^^^^^^^^^^

``SDLK_MEDIA_PLAY``, ``SDLK_MEDIA_PAUSE``, ``SDLK_MEDIA_PLAY_PAUSE``,
``SDLK_MEDIA_STOP``, ``SDLK_MEDIA_NEXT_TRACK``, ``SDLK_MEDIA_PREVIOUS_TRACK``,
``SDLK_MEDIA_FAST_FORWARD``, ``SDLK_MEDIA_REWIND``, ``SDLK_MEDIA_RECORD``,
``SDLK_MEDIA_EJECT``, ``SDLK_MEDIA_SELECT``, ``SDLK_MUTE``,
``SDLK_VOLUMEDOWN``, ``SDLK_VOLUMEUP``, ``SDLK_CHANNEL_INCREMENT``,
``SDLK_CHANNEL_DECREMENT``, ``SDLK_POWER``, ``SDLK_SLEEP``, ``SDLK_WAKE``

Application control and misc
^^^^^^^^^^^^^^^^^^^^^^^^^^^^

``SDLK_AC_BACK``, ``SDLK_AC_BOOKMARKS``, ``SDLK_AC_CLOSE``, ``SDLK_AC_EXIT``,
``SDLK_AC_FORWARD``, ``SDLK_AC_HOME``, ``SDLK_AC_NEW``, ``SDLK_AC_OPEN``,
``SDLK_AC_PRINT``, ``SDLK_AC_PROPERTIES``, ``SDLK_AC_REFRESH``,
``SDLK_AC_SAVE``, ``SDLK_AC_SEARCH``, ``SDLK_AC_STOP``, ``SDLK_AGAIN``,
``SDLK_ALTERASE``, ``SDLK_APPLICATION``, ``SDLK_CALL``, ``SDLK_CANCEL``,
``SDLK_CLEARAGAIN``, ``SDLK_COPY``, ``SDLK_CRSEL``, ``SDLK_CUT``,
``SDLK_ENDCALL``, ``SDLK_EXECUTE``, ``SDLK_EXSEL``, ``SDLK_FIND``,
``SDLK_FRONT``, ``SDLK_HELP``, ``SDLK_MENU``, ``SDLK_OPER``, ``SDLK_OUT``,
``SDLK_PASTE``, ``SDLK_SELECT``, ``SDLK_SOFTLEFT``, ``SDLK_SOFTRIGHT``,
``SDLK_STOP``, ``SDLK_SYSREQ``, ``SDLK_UNDO``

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
