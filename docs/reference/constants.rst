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

Rendering (``TEXTUREACCESS_*``, ``SCALEMODE_*``, ``FLIP_*``, ``LOGICAL_PRESENTATION_*``, ``PIXELFORMAT_*``)
------------------------------------------------------------------------------------------------------------

Used by :meth:`Renderer.create_texture`, :attr:`Texture.scale_mode`,
:meth:`Renderer.draw_texture_rotated`, :attr:`Renderer.logical_presentation`
and :attr:`Renderer.vsync`. :attr:`Renderer.blend_mode` and
:attr:`Texture.blend_mode` take the values of ``sdl3.blendmode.BlendMode``.

.. data:: TEXTUREACCESS_STATIC
.. data:: TEXTUREACCESS_STREAMING
.. data:: TEXTUREACCESS_TARGET
.. data:: SCALEMODE_NEAREST
.. data:: SCALEMODE_LINEAR
.. data:: SCALEMODE_PIXELART
.. data:: FLIP_NONE
.. data:: FLIP_HORIZONTAL
.. data:: FLIP_VERTICAL
.. data:: FLIP_HORIZONTAL_AND_VERTICAL
.. data:: LOGICAL_PRESENTATION_DISABLED
.. data:: LOGICAL_PRESENTATION_STRETCH
.. data:: LOGICAL_PRESENTATION_LETTERBOX
.. data:: LOGICAL_PRESENTATION_OVERSCAN
.. data:: LOGICAL_PRESENTATION_INTEGER_SCALE
.. data:: RENDERER_VSYNC_DISABLED
.. data:: RENDERER_VSYNC_ADAPTIVE
.. data:: PIXELFORMAT_RGBA8888
.. data:: PIXELFORMAT_ARGB8888
.. data:: PIXELFORMAT_ABGR8888
.. data:: PIXELFORMAT_BGRA8888
.. data:: PIXELFORMAT_RGBA32
.. data:: PIXELFORMAT_RGB24
.. data:: PIXELFORMAT_UNKNOWN
.. data:: PIXELFORMAT_INDEX1LSB
.. data:: PIXELFORMAT_INDEX1MSB
.. data:: PIXELFORMAT_INDEX2LSB
.. data:: PIXELFORMAT_INDEX2MSB
.. data:: PIXELFORMAT_INDEX4LSB
.. data:: PIXELFORMAT_INDEX4MSB
.. data:: PIXELFORMAT_INDEX8
.. data:: PIXELFORMAT_RGB332
.. data:: PIXELFORMAT_XRGB4444
.. data:: PIXELFORMAT_ARGB4444
.. data:: PIXELFORMAT_ARGB1555
.. data:: PIXELFORMAT_RGB565
.. data:: PIXELFORMAT_BGR565
.. data:: PIXELFORMAT_BGR24
.. data:: PIXELFORMAT_XRGB8888
.. data:: PIXELFORMAT_XBGR8888
.. data:: PIXELFORMAT_RGBX8888
.. data:: PIXELFORMAT_ARGB2101010
.. data:: PIXELFORMAT_RGBA128_FLOAT
.. data:: PIXELFORMAT_ARGB32
.. data:: PIXELFORMAT_BGRA32
.. data:: PIXELFORMAT_ABGR32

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

.. data:: EVENT_WINDOW_SHOWN

   Window was shown.

.. data:: EVENT_WINDOW_HIDDEN

   Window was hidden.

.. data:: EVENT_WINDOW_EXPOSED

   Window was exposed and should be redrawn; ``data1`` is 1 during a live resize.

.. data:: EVENT_WINDOW_MOVED

   Window was moved to ``data1``, ``data2``.

.. data:: EVENT_WINDOW_RESIZED

   Window was resized to ``data1`` x ``data2``.

.. data:: EVENT_WINDOW_PIXEL_SIZE_CHANGED

   Pixel size of the window changed to ``data1`` x ``data2``.

.. data:: EVENT_WINDOW_METAL_VIEW_RESIZED

   Pixel size of a Metal view of the window changed.

.. data:: EVENT_WINDOW_MINIMIZED

   Window was minimized.

.. data:: EVENT_WINDOW_MAXIMIZED

   Window was maximized.

.. data:: EVENT_WINDOW_RESTORED

   Window was restored to its normal size and position.

.. data:: EVENT_WINDOW_MOUSE_ENTER

   Window gained mouse focus.

.. data:: EVENT_WINDOW_MOUSE_LEAVE

   Window lost mouse focus.

.. data:: EVENT_WINDOW_FOCUS_GAINED

   Window gained keyboard focus.

.. data:: EVENT_WINDOW_FOCUS_LOST

   Window lost keyboard focus.

.. data:: EVENT_WINDOW_CLOSE_REQUESTED

   The window manager asked for the window to be closed.

.. data:: EVENT_WINDOW_HIT_TEST

   A hit test on the window was not normal.

.. data:: EVENT_WINDOW_ICCPROF_CHANGED

   The ICC profile of the window's display changed.

.. data:: EVENT_WINDOW_DISPLAY_CHANGED

   Window was moved to display ``data1``.

.. data:: EVENT_WINDOW_DISPLAY_SCALE_CHANGED

   Display scale of the window changed.

.. data:: EVENT_WINDOW_SAFE_AREA_CHANGED

   Safe area of the window changed.

.. data:: EVENT_WINDOW_OCCLUDED

   Window was occluded.

.. data:: EVENT_WINDOW_ENTER_FULLSCREEN

   Window entered fullscreen mode.

.. data:: EVENT_WINDOW_LEAVE_FULLSCREEN

   Window left fullscreen mode.

.. data:: EVENT_WINDOW_DESTROYED

   Window was destroyed.

.. data:: EVENT_WINDOW_HDR_STATE_CHANGED

   HDR properties of the window changed.

.. data:: EVENT_TEXT_EDITING

   Text composition changed: ``text``, ``start``, ``length``.

.. data:: EVENT_TEXT_INPUT

   Text was entered: ``text``.

.. data:: EVENT_MOUSE_WHEEL

   Mouse wheel moved: ``wheel_x``, ``wheel_y``, ``direction``, ``mouse_x``, ``mouse_y``.

.. data:: EVENT_FINGER_DOWN

   Finger touched a touch device.

.. data:: EVENT_FINGER_UP

   Finger was lifted.

.. data:: EVENT_FINGER_MOTION

   Finger moved.

.. data:: EVENT_FINGER_CANCELED

   Touch was canceled by the system.

.. data:: EVENT_PINCH_BEGIN

   Pinch gesture started.

.. data:: EVENT_PINCH_UPDATE

   Pinch gesture changed by ``scale``.

.. data:: EVENT_PINCH_END

   Pinch gesture ended.

.. data:: EVENT_DROP_FILE

   File was dropped; ``text`` is its path.

.. data:: EVENT_DROP_TEXT

   Text was dropped: ``text``.

.. data:: EVENT_DROP_BEGIN

   A set of drops is starting.

.. data:: EVENT_DROP_COMPLETE

   The current set of drops is complete.

.. data:: EVENT_DROP_POSITION

   A drag moved over the window to ``drop_x``, ``drop_y``.

.. data:: EVENT_SENSOR_UPDATE

   Sensor was updated; ``data`` holds its values.

.. data:: EVENT_PEN_PROXIMITY_IN

   Pen became available.

.. data:: EVENT_PEN_PROXIMITY_OUT

   Pen became unavailable.

.. data:: EVENT_PEN_DOWN

   Pen touched the surface.

.. data:: EVENT_PEN_UP

   Pen left the surface.

.. data:: EVENT_PEN_BUTTON_DOWN

   Pen button pressed.

.. data:: EVENT_PEN_BUTTON_UP

   Pen button released.

.. data:: EVENT_PEN_MOTION

   Pen moved.

.. data:: EVENT_PEN_AXIS

   Pen ``axis`` changed to ``pen_value``.

.. data:: EVENT_USER

   First of the event types reserved for applications (up to ``0xFFFF``).

Mouse wheel directions (``MOUSEWHEEL_*``)
-----------------------------------------

Values reported by :attr:`Event.direction`.

.. data:: MOUSEWHEEL_NORMAL

   The scroll direction is normal.

.. data:: MOUSEWHEEL_FLIPPED

   The scroll direction is flipped ("natural"); multiply ``wheel_x`` and
   ``wheel_y`` by -1 to undo it.

Joystick hats (``HAT_*``)
-------------------------

Values returned by :meth:`Joystick.get_hat`.

.. data:: HAT_CENTERED

   Hat is not pushed.

.. data:: HAT_UP

   Hat pushed up.

.. data:: HAT_RIGHT

   Hat pushed right.

.. data:: HAT_DOWN

   Hat pushed down.

.. data:: HAT_LEFT

   Hat pushed left.

.. data:: HAT_RIGHTUP

   Hat pushed right and up.

.. data:: HAT_RIGHTDOWN

   Hat pushed right and down.

.. data:: HAT_LEFTUP

   Hat pushed left and up.

.. data:: HAT_LEFTDOWN

   Hat pushed left and down.

Joystick connection (``JOYSTICK_CONNECTION_*``)
-----------------------------------------------

Values of :attr:`Joystick.connection_state` and :attr:`Gamepad.connection_state`.

.. data:: JOYSTICK_CONNECTION_UNKNOWN

   Connection type is unknown.

.. data:: JOYSTICK_CONNECTION_WIRED

   Wired connection.

.. data:: JOYSTICK_CONNECTION_WIRELESS

   Wireless connection.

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

Default audio devices (``AUDIO_DEVICE_*``)
------------------------------------------

Device IDs accepted by :class:`AudioDevice`, :func:`get_audio_device_name`
and :func:`get_audio_device_format`.

.. data:: AUDIO_DEVICE_DEFAULT_PLAYBACK
.. data:: AUDIO_DEVICE_DEFAULT_RECORDING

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

Scancodes (``SCANCODE_*``)
--------------------------

Physical key positions, independent of the keyboard layout, mirroring
``SDL_Scancode``: for example ``SCANCODE_UNKNOWN``, ``SCANCODE_A`` –
``SCANCODE_Z``, ``SCANCODE_1`` – ``SCANCODE_0``, ``SCANCODE_F1`` –
``SCANCODE_F24``, ``SCANCODE_KP_0`` – ``SCANCODE_KP_9``, ``SCANCODE_UP``,
``SCANCODE_LSHIFT`` and ``SCANCODE_RETURN``. Every ``SDL_SCANCODE_*`` key is
exported without the ``SDL_`` prefix (``RESERVED`` and ``COUNT``, which are
not keys, are omitted). Convert them with :func:`get_key_from_scancode` and
:func:`get_scancode_from_key`.

Key modifiers (``KMOD_*``)
--------------------------

Bit flags used by :func:`get_mod_state` and :func:`set_mod_state`:
``KMOD_NONE``, ``KMOD_LSHIFT``, ``KMOD_RSHIFT``, ``KMOD_LEVEL5``, ``KMOD_LCTRL``, ``KMOD_RCTRL``, ``KMOD_LALT``, ``KMOD_RALT``, ``KMOD_LGUI``, ``KMOD_RGUI``, ``KMOD_NUM``, ``KMOD_CAPS``, ``KMOD_MODE``, ``KMOD_SCROLL``, and the
combined masks ``KMOD_CTRL``, ``KMOD_SHIFT``, ``KMOD_ALT`` and ``KMOD_GUI``.

Satellite-module constants
--------------------------

``sdl3.ttf``
   ``TTF_STYLE_NORMAL``, ``TTF_STYLE_BOLD``, ``TTF_STYLE_ITALIC``,
   ``TTF_STYLE_UNDERLINE``, ``TTF_STYLE_STRIKETHROUGH``,
   ``TTF_HINTING_NORMAL``, ``TTF_HINTING_LIGHT``, ``TTF_HINTING_MONO``,
   ``TTF_HINTING_NONE``, ``TTF_HINTING_LIGHT_SUBPIXEL``.

``sdl3.gpu``
   ``GPU_SHADERFORMAT_SPIRV``, ``GPU_SHADERFORMAT_DXBC``,
   ``GPU_SHADERFORMAT_DXIL``, ``GPU_SHADERFORMAT_MSL``,
   ``GPU_SHADERFORMAT_METALLIB``, ``GPUSHADERSTAGE_VERTEX``,
   ``GPUSHADERSTAGE_FRAGMENT``.

   ``GPU_TEXTUREFORMAT_INVALID``, ``GPU_TEXTUREFORMAT_A8_UNORM``,
   ``GPU_TEXTUREFORMAT_R8_UNORM``, ``GPU_TEXTUREFORMAT_R8G8_UNORM``,
   ``GPU_TEXTUREFORMAT_R8G8B8A8_UNORM``, ``GPU_TEXTUREFORMAT_R16_UNORM``,
   ``GPU_TEXTUREFORMAT_R16G16_UNORM``,
   ``GPU_TEXTUREFORMAT_R16G16B16A16_UNORM``,
   ``GPU_TEXTUREFORMAT_R10G10B10A2_UNORM``,
   ``GPU_TEXTUREFORMAT_B5G6R5_UNORM``, ``GPU_TEXTUREFORMAT_B5G5R5A1_UNORM``,
   ``GPU_TEXTUREFORMAT_B4G4R4A4_UNORM``, ``GPU_TEXTUREFORMAT_B8G8R8A8_UNORM``,
   ``GPU_TEXTUREFORMAT_BC1_RGBA_UNORM``, ``GPU_TEXTUREFORMAT_BC2_RGBA_UNORM``,
   ``GPU_TEXTUREFORMAT_BC3_RGBA_UNORM``, ``GPU_TEXTUREFORMAT_BC4_R_UNORM``,
   ``GPU_TEXTUREFORMAT_BC5_RG_UNORM``, ``GPU_TEXTUREFORMAT_BC7_RGBA_UNORM``,
   ``GPU_TEXTUREFORMAT_BC6H_RGB_FLOAT``,
   ``GPU_TEXTUREFORMAT_BC6H_RGB_UFLOAT``, ``GPU_TEXTUREFORMAT_R8_SNORM``,
   ``GPU_TEXTUREFORMAT_R8G8_SNORM``, ``GPU_TEXTUREFORMAT_R8G8B8A8_SNORM``,
   ``GPU_TEXTUREFORMAT_R16_SNORM``, ``GPU_TEXTUREFORMAT_R16G16_SNORM``,
   ``GPU_TEXTUREFORMAT_R16G16B16A16_SNORM``, ``GPU_TEXTUREFORMAT_R16_FLOAT``,
   ``GPU_TEXTUREFORMAT_R16G16_FLOAT``,
   ``GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT``, ``GPU_TEXTUREFORMAT_R32_FLOAT``,
   ``GPU_TEXTUREFORMAT_R32G32_FLOAT``,
   ``GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT``,
   ``GPU_TEXTUREFORMAT_R11G11B10_UFLOAT``, ``GPU_TEXTUREFORMAT_R8_UINT``,
   ``GPU_TEXTUREFORMAT_R8G8_UINT``, ``GPU_TEXTUREFORMAT_R8G8B8A8_UINT``,
   ``GPU_TEXTUREFORMAT_R16_UINT``, ``GPU_TEXTUREFORMAT_R16G16_UINT``,
   ``GPU_TEXTUREFORMAT_R16G16B16A16_UINT``, ``GPU_TEXTUREFORMAT_R32_UINT``,
   ``GPU_TEXTUREFORMAT_R32G32_UINT``, ``GPU_TEXTUREFORMAT_R32G32B32A32_UINT``,
   ``GPU_TEXTUREFORMAT_R8_INT``, ``GPU_TEXTUREFORMAT_R8G8_INT``,
   ``GPU_TEXTUREFORMAT_R8G8B8A8_INT``, ``GPU_TEXTUREFORMAT_R16_INT``,
   ``GPU_TEXTUREFORMAT_R16G16_INT``, ``GPU_TEXTUREFORMAT_R16G16B16A16_INT``,
   ``GPU_TEXTUREFORMAT_R32_INT``, ``GPU_TEXTUREFORMAT_R32G32_INT``,
   ``GPU_TEXTUREFORMAT_R32G32B32A32_INT``,
   ``GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_BC2_RGBA_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_BC3_RGBA_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB``, ``GPU_TEXTUREFORMAT_D16_UNORM``,
   ``GPU_TEXTUREFORMAT_D24_UNORM``, ``GPU_TEXTUREFORMAT_D32_FLOAT``,
   ``GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT``,
   ``GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT``,
   ``GPU_TEXTUREFORMAT_ASTC_4x4_UNORM``, ``GPU_TEXTUREFORMAT_ASTC_5x4_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_5x5_UNORM``, ``GPU_TEXTUREFORMAT_ASTC_6x5_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_6x6_UNORM``, ``GPU_TEXTUREFORMAT_ASTC_8x5_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_8x6_UNORM``, ``GPU_TEXTUREFORMAT_ASTC_8x8_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_10x5_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_10x6_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_10x8_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_10x10_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_12x10_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_12x12_UNORM``,
   ``GPU_TEXTUREFORMAT_ASTC_4x4_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_5x4_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_5x5_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_6x5_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_6x6_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_8x5_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_8x6_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_8x8_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_10x5_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_10x6_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_10x8_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_10x10_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_12x10_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_12x12_UNORM_SRGB``,
   ``GPU_TEXTUREFORMAT_ASTC_4x4_FLOAT``, ``GPU_TEXTUREFORMAT_ASTC_5x4_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_5x5_FLOAT``, ``GPU_TEXTUREFORMAT_ASTC_6x5_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_6x6_FLOAT``, ``GPU_TEXTUREFORMAT_ASTC_8x5_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_8x6_FLOAT``, ``GPU_TEXTUREFORMAT_ASTC_8x8_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_10x5_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_10x6_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_10x8_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_10x10_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_12x10_FLOAT``,
   ``GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT``.

   ``GPU_TEXTUREUSAGE_SAMPLER``, ``GPU_TEXTUREUSAGE_COLOR_TARGET``,
   ``GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET``,
   ``GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ``,
   ``GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ``,
   ``GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE``,
   ``GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE``.

   ``GPU_TEXTURETYPE_2D``, ``GPU_TEXTURETYPE_2D_ARRAY``,
   ``GPU_TEXTURETYPE_3D``, ``GPU_TEXTURETYPE_CUBE``,
   ``GPU_TEXTURETYPE_CUBE_ARRAY``.

   ``GPU_SAMPLECOUNT_1``, ``GPU_SAMPLECOUNT_2``, ``GPU_SAMPLECOUNT_4``,
   ``GPU_SAMPLECOUNT_8``.

   ``GPU_BUFFERUSAGE_VERTEX``, ``GPU_BUFFERUSAGE_INDEX``,
   ``GPU_BUFFERUSAGE_INDIRECT``, ``GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ``,
   ``GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ``,
   ``GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE``.

   ``GPU_TRANSFERBUFFERUSAGE_UPLOAD``, ``GPU_TRANSFERBUFFERUSAGE_DOWNLOAD``.

   ``GPU_PRIMITIVETYPE_TRIANGLELIST``, ``GPU_PRIMITIVETYPE_TRIANGLESTRIP``,
   ``GPU_PRIMITIVETYPE_LINELIST``, ``GPU_PRIMITIVETYPE_LINESTRIP``,
   ``GPU_PRIMITIVETYPE_POINTLIST``.

   ``GPU_LOADOP_LOAD``, ``GPU_LOADOP_CLEAR``, ``GPU_LOADOP_DONT_CARE``.

   ``GPU_STOREOP_STORE``, ``GPU_STOREOP_DONT_CARE``, ``GPU_STOREOP_RESOLVE``,
   ``GPU_STOREOP_RESOLVE_AND_STORE``.

   ``GPU_INDEXELEMENTSIZE_16BIT``, ``GPU_INDEXELEMENTSIZE_32BIT``.

   ``GPU_VERTEXELEMENTFORMAT_INVALID``, ``GPU_VERTEXELEMENTFORMAT_INT``,
   ``GPU_VERTEXELEMENTFORMAT_INT2``, ``GPU_VERTEXELEMENTFORMAT_INT3``,
   ``GPU_VERTEXELEMENTFORMAT_INT4``, ``GPU_VERTEXELEMENTFORMAT_UINT``,
   ``GPU_VERTEXELEMENTFORMAT_UINT2``, ``GPU_VERTEXELEMENTFORMAT_UINT3``,
   ``GPU_VERTEXELEMENTFORMAT_UINT4``, ``GPU_VERTEXELEMENTFORMAT_FLOAT``,
   ``GPU_VERTEXELEMENTFORMAT_FLOAT2``, ``GPU_VERTEXELEMENTFORMAT_FLOAT3``,
   ``GPU_VERTEXELEMENTFORMAT_FLOAT4``, ``GPU_VERTEXELEMENTFORMAT_BYTE2``,
   ``GPU_VERTEXELEMENTFORMAT_BYTE4``, ``GPU_VERTEXELEMENTFORMAT_UBYTE2``,
   ``GPU_VERTEXELEMENTFORMAT_UBYTE4``, ``GPU_VERTEXELEMENTFORMAT_BYTE2_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_BYTE4_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_UBYTE2_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_SHORT2``, ``GPU_VERTEXELEMENTFORMAT_SHORT4``,
   ``GPU_VERTEXELEMENTFORMAT_USHORT2``, ``GPU_VERTEXELEMENTFORMAT_USHORT4``,
   ``GPU_VERTEXELEMENTFORMAT_SHORT2_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_SHORT4_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_USHORT2_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_USHORT4_NORM``,
   ``GPU_VERTEXELEMENTFORMAT_HALF2``, ``GPU_VERTEXELEMENTFORMAT_HALF4``.

   ``GPU_VERTEXINPUTRATE_VERTEX``, ``GPU_VERTEXINPUTRATE_INSTANCE``.

   ``GPU_FILLMODE_FILL``, ``GPU_FILLMODE_LINE``.

   ``GPU_CULLMODE_NONE``, ``GPU_CULLMODE_FRONT``, ``GPU_CULLMODE_BACK``.

   ``GPU_FRONTFACE_COUNTER_CLOCKWISE``, ``GPU_FRONTFACE_CLOCKWISE``.

   ``GPU_COMPAREOP_INVALID``, ``GPU_COMPAREOP_NEVER``, ``GPU_COMPAREOP_LESS``,
   ``GPU_COMPAREOP_EQUAL``, ``GPU_COMPAREOP_LESS_OR_EQUAL``,
   ``GPU_COMPAREOP_GREATER``, ``GPU_COMPAREOP_NOT_EQUAL``,
   ``GPU_COMPAREOP_GREATER_OR_EQUAL``, ``GPU_COMPAREOP_ALWAYS``.

   ``GPU_STENCILOP_INVALID``, ``GPU_STENCILOP_KEEP``, ``GPU_STENCILOP_ZERO``,
   ``GPU_STENCILOP_REPLACE``, ``GPU_STENCILOP_INCREMENT_AND_CLAMP``,
   ``GPU_STENCILOP_DECREMENT_AND_CLAMP``, ``GPU_STENCILOP_INVERT``,
   ``GPU_STENCILOP_INCREMENT_AND_WRAP``, ``GPU_STENCILOP_DECREMENT_AND_WRAP``.

   ``GPU_BLENDOP_INVALID``, ``GPU_BLENDOP_ADD``, ``GPU_BLENDOP_SUBTRACT``,
   ``GPU_BLENDOP_REVERSE_SUBTRACT``, ``GPU_BLENDOP_MIN``, ``GPU_BLENDOP_MAX``.

   ``GPU_BLENDFACTOR_INVALID``, ``GPU_BLENDFACTOR_ZERO``,
   ``GPU_BLENDFACTOR_ONE``, ``GPU_BLENDFACTOR_SRC_COLOR``,
   ``GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR``, ``GPU_BLENDFACTOR_DST_COLOR``,
   ``GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR``, ``GPU_BLENDFACTOR_SRC_ALPHA``,
   ``GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA``, ``GPU_BLENDFACTOR_DST_ALPHA``,
   ``GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA``,
   ``GPU_BLENDFACTOR_CONSTANT_COLOR``,
   ``GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR``,
   ``GPU_BLENDFACTOR_SRC_ALPHA_SATURATE``.

   ``GPU_COLORCOMPONENT_R``, ``GPU_COLORCOMPONENT_G``,
   ``GPU_COLORCOMPONENT_B``, ``GPU_COLORCOMPONENT_A``.

   ``GPU_FILTER_NEAREST``, ``GPU_FILTER_LINEAR``.

   ``GPU_SAMPLERMIPMAPMODE_NEAREST``, ``GPU_SAMPLERMIPMAPMODE_LINEAR``.

   ``GPU_SAMPLERADDRESSMODE_REPEAT``,
   ``GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT``,
   ``GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE``.

   ``GPU_CUBEMAPFACE_POSITIVEX``, ``GPU_CUBEMAPFACE_NEGATIVEX``,
   ``GPU_CUBEMAPFACE_POSITIVEY``, ``GPU_CUBEMAPFACE_NEGATIVEY``,
   ``GPU_CUBEMAPFACE_POSITIVEZ``, ``GPU_CUBEMAPFACE_NEGATIVEZ``.

``sdl3.shadercross`` (optional, see :ref:`install-shadercross`)
   ``SHADERCROSS_SHADERSTAGE_VERTEX``, ``SHADERCROSS_SHADERSTAGE_FRAGMENT``,
   ``SHADERCROSS_SHADERSTAGE_COMPUTE``.
