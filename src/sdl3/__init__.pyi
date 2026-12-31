from __future__ import annotations

from collections.abc import Iterator, Sequence
from typing import Any

from . import gpu as gpu
from . import image as image
from . import mixer as mixer
from . import net as net
from . import shadercross as shadercross
from . import ttf as ttf

class SdlError(Exception): ...

INIT_AUDIO: int
INIT_VIDEO: int
INIT_JOYSTICK: int
INIT_HAPTIC: int
INIT_GAMEPAD: int
INIT_EVENTS: int
INIT_SENSOR: int
INIT_CAMERA: int

WINDOW_FULLSCREEN: int
WINDOW_OPENGL: int
WINDOW_HIDDEN: int
WINDOW_BORDERLESS: int
WINDOW_RESIZABLE: int
WINDOW_MINIMIZED: int
WINDOW_MAXIMIZED: int
WINDOW_ALWAYS_ON_TOP: int
WINDOW_VULKAN: int
WINDOW_METAL: int

EVENT_QUIT: int
EVENT_KEY_DOWN: int
EVENT_KEY_UP: int
EVENT_MOUSE_MOTION: int
EVENT_MOUSE_BUTTON_DOWN: int
EVENT_MOUSE_BUTTON_UP: int
EVENT_JOYSTICK_ADDED: int
EVENT_JOYSTICK_REMOVED: int
EVENT_GAMEPAD_ADDED: int
EVENT_GAMEPAD_REMOVED: int

AUDIO_U8: int
AUDIO_S8: int
AUDIO_S16LSB: int
AUDIO_S16MSB: int
AUDIO_S16SYS: int
AUDIO_S32SYS: int
AUDIO_F32SYS: int

def init(flags: int = INIT_VIDEO) -> None: ...
def quit() -> None: ...
def init_subsystem(flags: int) -> None: ...
def quit_subsystem(flags: int) -> None: ...
def was_init(flags: int = 0) -> int: ...
def get_version() -> tuple[int, int, int]: ...
def get_error() -> str: ...
def get_platform() -> str: ...
def get_keyboard_state() -> set[int]: ...
def pump_events() -> None: ...
def poll_event() -> Event | None: ...
def poll_events() -> Iterator[Event]: ...
def wait_event(timeout_ms: int) -> Event | None: ...
def get_joysticks() -> list[int]: ...
def get_gamepads() -> list[int]: ...

class Event:
    @property
    def type(self) -> int: ...
    @property
    def timestamp(self) -> int: ...
    @property
    def window_id(self) -> int: ...
    @property
    def key(self) -> int: ...
    @property
    def scancode(self) -> int: ...
    @property
    def mod(self) -> int: ...
    @property
    def x(self) -> int: ...
    @property
    def y(self) -> int: ...
    @property
    def button(self) -> int: ...
    @property
    def clicks(self) -> int: ...
    @property
    def which(self) -> int: ...
    @property
    def axis(self) -> int: ...
    @property
    def value(self) -> int: ...
    @property
    def state(self) -> int: ...

class Surface:
    @property
    def width(self) -> int: ...
    @property
    def height(self) -> int: ...
    @property
    def pitch(self) -> int: ...
    @property
    def format(self) -> int: ...
    def close(self) -> None: ...
    def __enter__(self) -> Surface: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Texture:
    @property
    def width(self) -> int: ...
    @property
    def height(self) -> int: ...
    @property
    def size(self) -> tuple[int, int]: ...
    def close(self) -> None: ...
    def __enter__(self) -> Texture: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Window:
    def __init__(self, title: str, width: int, height: int, flags: int = 0) -> None: ...
    @property
    def title(self) -> str: ...
    @title.setter
    def title(self, value: str) -> None: ...
    @property
    def size(self) -> tuple[int, int]: ...
    @size.setter
    def size(self, value: tuple[int, int]) -> None: ...
    @property
    def position(self) -> tuple[int, int]: ...
    @position.setter
    def position(self, value: tuple[int, int]) -> None: ...
    @property
    def id(self) -> int: ...
    @property
    def flags(self) -> int: ...
    def show(self) -> None: ...
    def hide(self) -> None: ...
    def close(self) -> None: ...
    def destroy(self) -> None: ...
    def __enter__(self) -> Window: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Renderer:
    def __init__(self, window: Window, name: str | None = None) -> None: ...
    @property
    def draw_color(self) -> tuple[int, int, int, int]: ...
    @draw_color.setter
    def draw_color(self, value: Sequence[int]) -> None: ...
    def clear(
        self, r: int | None = None, g: int | None = None, b: int | None = None, a: int = 255
    ) -> None: ...
    def present(self) -> None: ...
    def fill_rect(self, x: float, y: float, w: float, h: float) -> None: ...
    def draw_rect(self, x: float, y: float, w: float, h: float) -> None: ...
    def create_texture_from_surface(self, surface: Surface) -> Texture: ...
    def draw_texture(
        self,
        texture: Texture,
        x: float = 0.0,
        y: float = 0.0,
        w: float | None = None,
        h: float | None = None,
        src: Sequence[float] | None = None,
    ) -> None: ...
    def destroy(self) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> Renderer: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class AudioDevice:
    def __init__(
        self,
        freq: int = 44100,
        format: int = AUDIO_S16SYS,
        channels: int = 2,
    ) -> None: ...
    @property
    def frequency(self) -> int: ...
    @property
    def format(self) -> int: ...
    @property
    def channels(self) -> int: ...
    def queue(self, data: bytes | bytearray | memoryview) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> AudioDevice: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Joystick:
    def __init__(self, instance_id: int) -> None: ...
    @property
    def name(self) -> str: ...
    @property
    def num_axes(self) -> int: ...
    @property
    def num_buttons(self) -> int: ...
    @property
    def axes(self) -> Sequence[int]: ...
    @property
    def buttons(self) -> Sequence[bool]: ...
    def get_axis(self, axis: int) -> int: ...
    def get_button(self, button: int) -> bool: ...
    def close(self) -> None: ...
    def __enter__(self) -> Joystick: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Gamepad:
    def __init__(self, instance_id: int) -> None: ...
    @property
    def name(self) -> str: ...
    @property
    def axes(self) -> Sequence[int]: ...
    @property
    def buttons(self) -> Sequence[bool]: ...
    def get_axis(self, axis: int) -> int: ...
    def get_button(self, button: int) -> bool: ...
    def close(self) -> None: ...
    def __enter__(self) -> Gamepad: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

SDLK_0: int
SDLK_1: int
SDLK_2: int
SDLK_3: int
SDLK_4: int
SDLK_5: int
SDLK_6: int
SDLK_7: int
SDLK_8: int
SDLK_9: int
SDLK_A: int
SDLK_AC_BACK: int
SDLK_AC_BOOKMARKS: int
SDLK_AC_CLOSE: int
SDLK_AC_EXIT: int
SDLK_AC_FORWARD: int
SDLK_AC_HOME: int
SDLK_AC_NEW: int
SDLK_AC_OPEN: int
SDLK_AC_PRINT: int
SDLK_AC_PROPERTIES: int
SDLK_AC_REFRESH: int
SDLK_AC_SAVE: int
SDLK_AC_SEARCH: int
SDLK_AC_STOP: int
SDLK_AGAIN: int
SDLK_ALTERASE: int
SDLK_AMPERSAND: int
SDLK_APOSTROPHE: int
SDLK_APPLICATION: int
SDLK_ASTERISK: int
SDLK_AT: int
SDLK_B: int
SDLK_BACKSLASH: int
SDLK_BACKSPACE: int
SDLK_C: int
SDLK_CALL: int
SDLK_CANCEL: int
SDLK_CAPSLOCK: int
SDLK_CARET: int
SDLK_CHANNEL_DECREMENT: int
SDLK_CHANNEL_INCREMENT: int
SDLK_CLEAR: int
SDLK_CLEARAGAIN: int
SDLK_COLON: int
SDLK_COMMA: int
SDLK_COPY: int
SDLK_CRSEL: int
SDLK_CURRENCYSUBUNIT: int
SDLK_CURRENCYUNIT: int
SDLK_CUT: int
SDLK_D: int
SDLK_DBLAPOSTROPHE: int
SDLK_DECIMALSEPARATOR: int
SDLK_DELETE: int
SDLK_DOLLAR: int
SDLK_DOWN: int
SDLK_E: int
SDLK_END: int
SDLK_ENDCALL: int
SDLK_EQUALS: int
SDLK_ESCAPE: int
SDLK_EXCLAIM: int
SDLK_EXECUTE: int
SDLK_EXSEL: int
SDLK_F: int
SDLK_F1: int
SDLK_F10: int
SDLK_F11: int
SDLK_F12: int
SDLK_F13: int
SDLK_F14: int
SDLK_F15: int
SDLK_F16: int
SDLK_F17: int
SDLK_F18: int
SDLK_F19: int
SDLK_F2: int
SDLK_F20: int
SDLK_F21: int
SDLK_F22: int
SDLK_F23: int
SDLK_F24: int
SDLK_F3: int
SDLK_F4: int
SDLK_F5: int
SDLK_F6: int
SDLK_F7: int
SDLK_F8: int
SDLK_F9: int
SDLK_FIND: int
SDLK_FRONT: int
SDLK_G: int
SDLK_GRAVE: int
SDLK_GREATER: int
SDLK_H: int
SDLK_HASH: int
SDLK_HELP: int
SDLK_HOME: int
SDLK_I: int
SDLK_INSERT: int
SDLK_J: int
SDLK_K: int
SDLK_KP_0: int
SDLK_KP_00: int
SDLK_KP_000: int
SDLK_KP_1: int
SDLK_KP_2: int
SDLK_KP_3: int
SDLK_KP_4: int
SDLK_KP_5: int
SDLK_KP_6: int
SDLK_KP_7: int
SDLK_KP_8: int
SDLK_KP_9: int
SDLK_KP_A: int
SDLK_KP_AMPERSAND: int
SDLK_KP_AT: int
SDLK_KP_B: int
SDLK_KP_BACKSPACE: int
SDLK_KP_BINARY: int
SDLK_KP_C: int
SDLK_KP_CLEAR: int
SDLK_KP_CLEARENTRY: int
SDLK_KP_COLON: int
SDLK_KP_COMMA: int
SDLK_KP_D: int
SDLK_KP_DBLAMPERSAND: int
SDLK_KP_DBLVERTICALBAR: int
SDLK_KP_DECIMAL: int
SDLK_KP_DIVIDE: int
SDLK_KP_E: int
SDLK_KP_ENTER: int
SDLK_KP_EQUALS: int
SDLK_KP_EQUALSAS400: int
SDLK_KP_EXCLAM: int
SDLK_KP_F: int
SDLK_KP_GREATER: int
SDLK_KP_HASH: int
SDLK_KP_HEXADECIMAL: int
SDLK_KP_LEFTBRACE: int
SDLK_KP_LEFTPAREN: int
SDLK_KP_LESS: int
SDLK_KP_MEMADD: int
SDLK_KP_MEMCLEAR: int
SDLK_KP_MEMDIVIDE: int
SDLK_KP_MEMMULTIPLY: int
SDLK_KP_MEMRECALL: int
SDLK_KP_MEMSTORE: int
SDLK_KP_MEMSUBTRACT: int
SDLK_KP_MINUS: int
SDLK_KP_MULTIPLY: int
SDLK_KP_OCTAL: int
SDLK_KP_PERCENT: int
SDLK_KP_PERIOD: int
SDLK_KP_PLUS: int
SDLK_KP_PLUSMINUS: int
SDLK_KP_POWER: int
SDLK_KP_RIGHTBRACE: int
SDLK_KP_RIGHTPAREN: int
SDLK_KP_SPACE: int
SDLK_KP_TAB: int
SDLK_KP_VERTICALBAR: int
SDLK_KP_XOR: int
SDLK_L: int
SDLK_LALT: int
SDLK_LCTRL: int
SDLK_LEFT: int
SDLK_LEFTBRACE: int
SDLK_LEFTBRACKET: int
SDLK_LEFTPAREN: int
SDLK_LEFT_TAB: int
SDLK_LESS: int
SDLK_LEVEL5_SHIFT: int
SDLK_LGUI: int
SDLK_LHYPER: int
SDLK_LMETA: int
SDLK_LSHIFT: int
SDLK_M: int
SDLK_MEDIA_EJECT: int
SDLK_MEDIA_FAST_FORWARD: int
SDLK_MEDIA_NEXT_TRACK: int
SDLK_MEDIA_PAUSE: int
SDLK_MEDIA_PLAY: int
SDLK_MEDIA_PLAY_PAUSE: int
SDLK_MEDIA_PREVIOUS_TRACK: int
SDLK_MEDIA_RECORD: int
SDLK_MEDIA_REWIND: int
SDLK_MEDIA_SELECT: int
SDLK_MEDIA_STOP: int
SDLK_MENU: int
SDLK_MINUS: int
SDLK_MODE: int
SDLK_MULTI_KEY_COMPOSE: int
SDLK_MUTE: int
SDLK_N: int
SDLK_NUMLOCKCLEAR: int
SDLK_O: int
SDLK_OPER: int
SDLK_OUT: int
SDLK_P: int
SDLK_PAGEDOWN: int
SDLK_PAGEUP: int
SDLK_PASTE: int
SDLK_PAUSE: int
SDLK_PERCENT: int
SDLK_PERIOD: int
SDLK_PIPE: int
SDLK_PLUS: int
SDLK_PLUSMINUS: int
SDLK_POWER: int
SDLK_PRINTSCREEN: int
SDLK_PRIOR: int
SDLK_Q: int
SDLK_QUESTION: int
SDLK_R: int
SDLK_RALT: int
SDLK_RCTRL: int
SDLK_RETURN: int
SDLK_RETURN2: int
SDLK_RGUI: int
SDLK_RHYPER: int
SDLK_RIGHT: int
SDLK_RIGHTBRACE: int
SDLK_RIGHTBRACKET: int
SDLK_RIGHTPAREN: int
SDLK_RMETA: int
SDLK_RSHIFT: int
SDLK_S: int
SDLK_SCROLLLOCK: int
SDLK_SELECT: int
SDLK_SEMICOLON: int
SDLK_SEPARATOR: int
SDLK_SLASH: int
SDLK_SLEEP: int
SDLK_SOFTLEFT: int
SDLK_SOFTRIGHT: int
SDLK_SPACE: int
SDLK_STOP: int
SDLK_SYSREQ: int
SDLK_T: int
SDLK_TAB: int
SDLK_THOUSANDSSEPARATOR: int
SDLK_TILDE: int
SDLK_U: int
SDLK_UNDERSCORE: int
SDLK_UNDO: int
SDLK_UNKNOWN: int
SDLK_UP: int
SDLK_V: int
SDLK_VOLUMEDOWN: int
SDLK_VOLUMEUP: int
SDLK_W: int
SDLK_WAKE: int
SDLK_X: int
SDLK_Y: int
SDLK_Z: int
