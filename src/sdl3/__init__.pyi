from __future__ import annotations

import os
from collections.abc import Iterator, Sequence
from typing import Any, overload

from . import app as app
from . import asyncio as asyncio
from . import blendmode as blendmode
from . import camera as camera
from . import filesystem as filesystem
from . import gl as gl
from . import gpu as gpu
from . import guid as guid
from . import haptic as haptic
from . import hidapi as hidapi
from . import image as image
from . import loadso as loadso
from . import metal as metal
from . import mixer as mixer
from . import mouse as mouse
from . import net as net
from . import process as process
from . import properties as properties
from . import rect as rect
from . import sensor as sensor
from . import shadercross as shadercross
from . import storage as storage
from . import system as system
from . import thread as thread
from . import timer as timer
from . import touch as touch
from . import ttf as ttf
from . import ui as ui
from . import vulkan as vulkan

class SdlError(RuntimeError): ...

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
EVENT_SENSOR_UPDATE: int

AUDIO_U8: int
AUDIO_S8: int
AUDIO_S16LSB: int
AUDIO_S16MSB: int
AUDIO_S16SYS: int
AUDIO_S32SYS: int
AUDIO_F32SYS: int

SDL_AUDIO_UNKNOWN: int
SDL_AUDIO_U8: int
SDL_AUDIO_S8: int
SDL_AUDIO_S16LE: int
SDL_AUDIO_S16BE: int
SDL_AUDIO_S16: int
SDL_AUDIO_S32LE: int
SDL_AUDIO_S32BE: int
SDL_AUDIO_S32: int
SDL_AUDIO_F32LE: int
SDL_AUDIO_F32BE: int
SDL_AUDIO_F32: int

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
def wait_event(timeout_ms: int = -1) -> Event | None: ...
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
    def data(self) -> tuple[float, ...]: ...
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
    @overload
    def clear(self) -> None: ...
    @overload
    def clear(self, r: int, g: int, b: int, a: int = 255) -> None: ...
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

K_0: int
K_1: int
K_2: int
K_3: int
K_4: int
K_5: int
K_6: int
K_7: int
K_8: int
K_9: int
K_A: int
K_AC_BACK: int
K_AC_BOOKMARKS: int
K_AC_CLOSE: int
K_AC_EXIT: int
K_AC_FORWARD: int
K_AC_HOME: int
K_AC_NEW: int
K_AC_OPEN: int
K_AC_PRINT: int
K_AC_PROPERTIES: int
K_AC_REFRESH: int
K_AC_SAVE: int
K_AC_SEARCH: int
K_AC_STOP: int
K_AGAIN: int
K_ALTERASE: int
K_AMPERSAND: int
K_APOSTROPHE: int
K_APPLICATION: int
K_ASTERISK: int
K_AT: int
K_B: int
K_BACKSLASH: int
K_BACKSPACE: int
K_C: int
K_CALL: int
K_CANCEL: int
K_CAPSLOCK: int
K_CARET: int
K_CHANNEL_DECREMENT: int
K_CHANNEL_INCREMENT: int
K_CLEAR: int
K_CLEARAGAIN: int
K_COLON: int
K_COMMA: int
K_COPY: int
K_CRSEL: int
K_CURRENCYSUBUNIT: int
K_CURRENCYUNIT: int
K_CUT: int
K_D: int
K_DBLAPOSTROPHE: int
K_DECIMALSEPARATOR: int
K_DELETE: int
K_DOLLAR: int
K_DOWN: int
K_E: int
K_END: int
K_ENDCALL: int
K_EQUALS: int
K_ESCAPE: int
K_EXCLAIM: int
K_EXECUTE: int
K_EXSEL: int
K_F: int
K_F1: int
K_F10: int
K_F11: int
K_F12: int
K_F13: int
K_F14: int
K_F15: int
K_F16: int
K_F17: int
K_F18: int
K_F19: int
K_F2: int
K_F20: int
K_F21: int
K_F22: int
K_F23: int
K_F24: int
K_F3: int
K_F4: int
K_F5: int
K_F6: int
K_F7: int
K_F8: int
K_F9: int
K_FIND: int
K_FRONT: int
K_G: int
K_GRAVE: int
K_GREATER: int
K_H: int
K_HASH: int
K_HELP: int
K_HOME: int
K_I: int
K_INSERT: int
K_J: int
K_K: int
K_KP_0: int
K_KP_00: int
K_KP_000: int
K_KP_1: int
K_KP_2: int
K_KP_3: int
K_KP_4: int
K_KP_5: int
K_KP_6: int
K_KP_7: int
K_KP_8: int
K_KP_9: int
K_KP_A: int
K_KP_AMPERSAND: int
K_KP_AT: int
K_KP_B: int
K_KP_BACKSPACE: int
K_KP_BINARY: int
K_KP_C: int
K_KP_CLEAR: int
K_KP_CLEARENTRY: int
K_KP_COLON: int
K_KP_COMMA: int
K_KP_D: int
K_KP_DBLAMPERSAND: int
K_KP_DBLVERTICALBAR: int
K_KP_DECIMAL: int
K_KP_DIVIDE: int
K_KP_E: int
K_KP_ENTER: int
K_KP_EQUALS: int
K_KP_EQUALSAS400: int
K_KP_EXCLAM: int
K_KP_F: int
K_KP_GREATER: int
K_KP_HASH: int
K_KP_HEXADECIMAL: int
K_KP_LEFTBRACE: int
K_KP_LEFTPAREN: int
K_KP_LESS: int
K_KP_MEMADD: int
K_KP_MEMCLEAR: int
K_KP_MEMDIVIDE: int
K_KP_MEMMULTIPLY: int
K_KP_MEMRECALL: int
K_KP_MEMSTORE: int
K_KP_MEMSUBTRACT: int
K_KP_MINUS: int
K_KP_MULTIPLY: int
K_KP_OCTAL: int
K_KP_PERCENT: int
K_KP_PERIOD: int
K_KP_PLUS: int
K_KP_PLUSMINUS: int
K_KP_POWER: int
K_KP_RIGHTBRACE: int
K_KP_RIGHTPAREN: int
K_KP_SPACE: int
K_KP_TAB: int
K_KP_VERTICALBAR: int
K_KP_XOR: int
K_L: int
K_LALT: int
K_LCTRL: int
K_LEFT: int
K_LEFTBRACE: int
K_LEFTBRACKET: int
K_LEFTPAREN: int
K_LEFT_TAB: int
K_LESS: int
K_LEVEL5_SHIFT: int
K_LGUI: int
K_LHYPER: int
K_LMETA: int
K_LSHIFT: int
K_M: int
K_MEDIA_EJECT: int
K_MEDIA_FAST_FORWARD: int
K_MEDIA_NEXT_TRACK: int
K_MEDIA_PAUSE: int
K_MEDIA_PLAY: int
K_MEDIA_PLAY_PAUSE: int
K_MEDIA_PREVIOUS_TRACK: int
K_MEDIA_RECORD: int
K_MEDIA_REWIND: int
K_MEDIA_SELECT: int
K_MEDIA_STOP: int
K_MENU: int
K_MINUS: int
K_MODE: int
K_MULTI_KEY_COMPOSE: int
K_MUTE: int
K_N: int
K_NUMLOCKCLEAR: int
K_O: int
K_OPER: int
K_OUT: int
K_P: int
K_PAGEDOWN: int
K_PAGEUP: int
K_PASTE: int
K_PAUSE: int
K_PERCENT: int
K_PERIOD: int
K_PIPE: int
K_PLUS: int
K_PLUSMINUS: int
K_POWER: int
K_PRINTSCREEN: int
K_PRIOR: int
K_Q: int
K_QUESTION: int
K_R: int
K_RALT: int
K_RCTRL: int
K_RETURN: int
K_RETURN2: int
K_RGUI: int
K_RHYPER: int
K_RIGHT: int
K_RIGHTBRACE: int
K_RIGHTBRACKET: int
K_RIGHTPAREN: int
K_RMETA: int
K_RSHIFT: int
K_S: int
K_SCROLLLOCK: int
K_SELECT: int
K_SEMICOLON: int
K_SEPARATOR: int
K_SLASH: int
K_SLEEP: int
K_SOFTLEFT: int
K_SOFTRIGHT: int
K_SPACE: int
K_STOP: int
K_SYSREQ: int
K_T: int
K_TAB: int
K_THOUSANDSSEPARATOR: int
K_TILDE: int
K_U: int
K_UNDERSCORE: int
K_UNDO: int
K_UNKNOWN: int
K_UP: int
K_V: int
K_VOLUMEDOWN: int
K_VOLUMEUP: int
K_W: int
K_WAKE: int
K_X: int
K_Y: int
K_Z: int

class IOStream:
    @classmethod
    def from_file(cls, path: str | os.PathLike[str], mode: str = "rb") -> IOStream: ...
    @classmethod
    def from_bytes(cls, buf: bytes | bytearray | memoryview) -> IOStream: ...
    @property
    def closed(self) -> bool: ...
    def read(self, size: int = -1) -> bytes: ...
    def readinto(self, buffer: bytearray | memoryview) -> int: ...
    def write(self, data: bytes | bytearray | memoryview) -> int: ...
    def seek(self, offset: int, whence: int = 0) -> int: ...
    def tell(self) -> int: ...
    def flush(self) -> None: ...
    def close(self) -> None: ...
    def readable(self) -> bool: ...
    def writable(self) -> bool: ...
    def seekable(self) -> bool: ...
    def __enter__(self) -> IOStream: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class AsyncIOQueue:
    @property
    def closed(self) -> bool: ...
    def poll_result(self) -> dict[str, Any] | None: ...
    def wait_result(self, timeout_ms: int = -1) -> dict[str, Any] | None: ...
    def close(self) -> None: ...
    def __enter__(self) -> AsyncIOQueue: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class AsyncIO:
    @classmethod
    def open_async(cls, path: str | os.PathLike[str], mode: str = "r") -> AsyncIO: ...
    @property
    def size(self) -> int: ...
    @property
    def closed(self) -> bool: ...
    def read_async(self, queue: AsyncIOQueue, offset: int, size: int, token: int) -> None: ...
    def write_async(
        self, queue: AsyncIOQueue, data: bytes | bytearray | memoryview, offset: int, token: int
    ) -> None: ...
    def close_async(self, queue: AsyncIOQueue, token: int) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> AsyncIO: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

def asyncio_load_file(queue: AsyncIOQueue, path: str | os.PathLike[str], token: int) -> None: ...
