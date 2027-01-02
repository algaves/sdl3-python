from __future__ import annotations

import os
from collections.abc import Callable, Iterable, Iterator, Sequence
from contextlib import AbstractContextManager
from typing import Any, Generic, NamedTuple, TypeVar, overload

from typing_extensions import Buffer as _Buffer

from . import app as app
from . import asyncio as asyncio
from . import blendmode as blendmode
from . import camera as camera
from . import filesystem as filesystem

# Optional: exists only when built with -DPYSDL3_WITH_GFX=ON.
from . import gfx as gfx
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

# Optional: exists only when built with -DPYSDL3_WITH_SHADERCROSS=ON; otherwise
# accessing or importing sdl3.shadercross raises ImportError.
from . import shadercross as shadercross

# Optional: exists only when built with -DPYSDL3_WITH_SOUND=ON.
from . import sound as sound
from . import storage as storage
from . import system as system
from . import thread as thread
from . import timer as timer
from . import touch as touch
from . import ttf as ttf
from . import ui as ui
from . import vulkan as vulkan
from .guid import GUID as _GUID
from .rect import ColorLike as _ColorLike
from .rect import ColorTuple as _ColorTuple
from .rect import FPointLike as _FPointLike
from .rect import FPointTuple as _FPointTuple
from .rect import FRectLike as _FRectLike
from .rect import PointLike as _PointLike
from .rect import PointTuple as _PointTuple
from .rect import RectLike as _RectLike
from .rect import RectTuple as _RectTuple
from .rect import VertexLike as _VertexLike
from .system import PowerInfo as _PowerInfo

_GetT = TypeVar("_GetT")
_SetT = TypeVar("_SetT")

class _Converted(Generic[_GetT, _SetT]):
    """Property that reads one type and accepts a wider one (older mypy rejects setters)."""

    def __get__(self, obj: object, owner: type | None = None) -> _GetT: ...
    def __set__(self, obj: object, value: _SetT) -> None: ...

class SdlError(RuntimeError):
    @classmethod
    def from_sdl(cls, fallback: str = "", *, clear: bool = True) -> SdlError: ...

class SdlMemoryError(SdlError, MemoryError): ...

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
EVENT_WINDOW_SHOWN: int
EVENT_WINDOW_HIDDEN: int
EVENT_WINDOW_EXPOSED: int
EVENT_WINDOW_MOVED: int
EVENT_WINDOW_RESIZED: int
EVENT_WINDOW_PIXEL_SIZE_CHANGED: int
EVENT_WINDOW_METAL_VIEW_RESIZED: int
EVENT_WINDOW_MINIMIZED: int
EVENT_WINDOW_MAXIMIZED: int
EVENT_WINDOW_RESTORED: int
EVENT_WINDOW_MOUSE_ENTER: int
EVENT_WINDOW_MOUSE_LEAVE: int
EVENT_WINDOW_FOCUS_GAINED: int
EVENT_WINDOW_FOCUS_LOST: int
EVENT_WINDOW_CLOSE_REQUESTED: int
EVENT_WINDOW_HIT_TEST: int
EVENT_WINDOW_ICCPROF_CHANGED: int
EVENT_WINDOW_DISPLAY_CHANGED: int
EVENT_WINDOW_DISPLAY_SCALE_CHANGED: int
EVENT_WINDOW_SAFE_AREA_CHANGED: int
EVENT_WINDOW_OCCLUDED: int
EVENT_WINDOW_ENTER_FULLSCREEN: int
EVENT_WINDOW_LEAVE_FULLSCREEN: int
EVENT_WINDOW_DESTROYED: int
EVENT_WINDOW_HDR_STATE_CHANGED: int
EVENT_KEY_DOWN: int
EVENT_KEY_UP: int
EVENT_TEXT_EDITING: int
EVENT_TEXT_INPUT: int
EVENT_MOUSE_MOTION: int
EVENT_MOUSE_BUTTON_DOWN: int
EVENT_MOUSE_BUTTON_UP: int
EVENT_MOUSE_WHEEL: int
EVENT_JOYSTICK_ADDED: int
EVENT_JOYSTICK_REMOVED: int
EVENT_GAMEPAD_ADDED: int
EVENT_GAMEPAD_REMOVED: int
EVENT_FINGER_DOWN: int
EVENT_FINGER_UP: int
EVENT_FINGER_MOTION: int
EVENT_FINGER_CANCELED: int
EVENT_PINCH_BEGIN: int
EVENT_PINCH_UPDATE: int
EVENT_PINCH_END: int
EVENT_DROP_FILE: int
EVENT_DROP_TEXT: int
EVENT_DROP_BEGIN: int
EVENT_DROP_COMPLETE: int
EVENT_DROP_POSITION: int
HAT_CENTERED: int
HAT_UP: int
HAT_RIGHT: int
HAT_DOWN: int
HAT_LEFT: int
HAT_RIGHTUP: int
HAT_RIGHTDOWN: int
HAT_LEFTUP: int
HAT_LEFTDOWN: int
JOYSTICK_CONNECTION_UNKNOWN: int
JOYSTICK_CONNECTION_WIRED: int
JOYSTICK_CONNECTION_WIRELESS: int
EVENT_SENSOR_UPDATE: int
EVENT_PEN_PROXIMITY_IN: int
EVENT_PEN_PROXIMITY_OUT: int
EVENT_PEN_DOWN: int
EVENT_PEN_UP: int
EVENT_PEN_BUTTON_DOWN: int
EVENT_PEN_BUTTON_UP: int
EVENT_PEN_MOTION: int
EVENT_PEN_AXIS: int
EVENT_USER: int

MOUSEWHEEL_NORMAL: int
MOUSEWHEEL_FLIPPED: int

AUDIO_U8: int
AUDIO_S8: int
AUDIO_S16LSB: int
AUDIO_S16MSB: int
AUDIO_S16SYS: int
AUDIO_S32SYS: int
AUDIO_F32SYS: int
AUDIO_DEVICE_DEFAULT_PLAYBACK: int
AUDIO_DEVICE_DEFAULT_RECORDING: int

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
def set_error(error: str | BaseException) -> None: ...
def clear_error() -> None: ...
def check_error() -> None: ...
def error_scope(*, bridge: bool = False) -> AbstractContextManager[object]: ...
def get_platform() -> str: ...
def get_revision() -> str: ...
def get_displays() -> list[int]: ...
def get_primary_display() -> int: ...
def get_display_name(display_id: int) -> str: ...
def get_display_bounds(display_id: int) -> _RectTuple: ...
def get_display_usable_bounds(display_id: int) -> _RectTuple: ...
def get_display_content_scale(display_id: int) -> float: ...
def get_current_display_mode(display_id: int) -> DisplayMode: ...
def get_fullscreen_display_modes(display_id: int) -> list[DisplayMode]: ...
def get_keyboard_state() -> set[int]: ...
def get_mod_state() -> int: ...
def set_mod_state(modstate: int) -> None: ...
def get_key_name(key: int) -> str: ...
def get_scancode_name(scancode: int) -> str: ...
def get_key_from_scancode(scancode: int, modstate: int = ..., key_event: bool = ...) -> int: ...
def get_scancode_from_key(key: int) -> tuple[int, int]: ...
def start_text_input(window: Window) -> None: ...
def stop_text_input(window: Window) -> None: ...
def text_input_active(window: Window) -> bool: ...
def set_text_input_area(window: Window, rect: _RectLike | None, cursor: int = 0) -> None: ...
def pump_events() -> None: ...
def poll_event() -> Event | None: ...
def poll_events() -> Iterator[Event]: ...
def wait_event(timeout_ms: int = -1) -> Event | None: ...
def push_event(event: Event, /) -> bool: ...
def peek_events(min_type: int = 0, max_type: int = 0xFFFF, max_events: int = -1) -> list[Event]: ...
def has_event(type: int) -> bool: ...
def flush_event(type: int) -> None: ...
def flush_events(min_type: int = 0, max_type: int = 0xFFFF) -> None: ...
def set_event_filter(callback: Callable[[Event], object] | None, /) -> None: ...
def add_event_watch(callback: Callable[[Event], object], /) -> None: ...
def remove_event_watch(callback: Callable[[Event], object], /) -> bool: ...
def get_joysticks() -> list[int]: ...
def get_gamepads() -> list[int]: ...
def add_gamepad_mapping(mapping: str) -> bool: ...
def add_gamepad_mappings_from_file(path: str | bytes | os.PathLike[str]) -> int: ...
def get_gamepad_mapping(guid: _GUID) -> str | None: ...

class Event:
    def __init__(
        self,
        type: int = 0,
        *,
        timestamp: int = ...,
        window_id: int = ...,
        key: int = ...,
        scancode: int = ...,
        mod: int = ...,
        x: float = ...,
        y: float = ...,
        button: int = ...,
        clicks: int = ...,
        which: int = ...,
        axis: int = ...,
        value: int = ...,
        state: int = ...,
        down: bool = ...,
        data1: int = ...,
        data2: int = ...,
        code: int = ...,
        wheel_x: float = ...,
        wheel_y: float = ...,
        direction: int = ...,
        mouse_x: float = ...,
        mouse_y: float = ...,
        start: int = ...,
        length: int = ...,
        drop_x: float = ...,
        drop_y: float = ...,
        touch_id: int = ...,
        finger_id: int = ...,
        touch_x: float = ...,
        touch_y: float = ...,
        touch_dx: float = ...,
        touch_dy: float = ...,
        pressure: float = ...,
        scale: float = ...,
        pen_state: int = ...,
        pen_x: float = ...,
        pen_y: float = ...,
        pen_value: float = ...,
        eraser: bool = ...,
        xrel: float = ...,
        yrel: float = ...,
        repeat: bool = ...,
        text: str = ...,
        source: str = ...,
    ) -> None: ...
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
    @property
    def down(self) -> bool: ...
    @property
    def data1(self) -> int: ...
    @property
    def data2(self) -> int: ...
    @property
    def code(self) -> int: ...
    @property
    def wheel_x(self) -> float: ...
    @property
    def wheel_y(self) -> float: ...
    @property
    def direction(self) -> int: ...
    @property
    def mouse_x(self) -> float: ...
    @property
    def mouse_y(self) -> float: ...
    @property
    def start(self) -> int: ...
    @property
    def length(self) -> int: ...
    @property
    def drop_x(self) -> float: ...
    @property
    def drop_y(self) -> float: ...
    @property
    def touch_id(self) -> int: ...
    @property
    def finger_id(self) -> int: ...
    @property
    def touch_x(self) -> float: ...
    @property
    def touch_y(self) -> float: ...
    @property
    def touch_dx(self) -> float: ...
    @property
    def touch_dy(self) -> float: ...
    @property
    def pressure(self) -> float: ...
    @property
    def scale(self) -> float: ...
    @property
    def pen_state(self) -> int: ...
    @property
    def pen_x(self) -> float: ...
    @property
    def pen_y(self) -> float: ...
    @property
    def pen_value(self) -> float: ...
    @property
    def eraser(self) -> bool: ...
    @property
    def xrel(self) -> float: ...
    @property
    def yrel(self) -> float: ...
    @property
    def repeat(self) -> bool: ...
    @property
    def text(self) -> str: ...
    @property
    def source(self) -> str: ...

class Surface:
    def __init__(self, width: int, height: int, format: int = ...) -> None: ...
    @classmethod
    def from_buffer(
        cls, data: _Buffer, width: int, height: int, format: int, pitch: int | None = None
    ) -> Surface: ...
    @classmethod
    def from_array(cls, array: _Buffer, format: int | None = None) -> Surface: ...
    def update(self, array: _Buffer) -> None: ...
    def __buffer__(self, flags: int, /) -> memoryview: ...
    @property
    def __array_interface__(self) -> dict[str, Any]: ...
    @property
    def width(self) -> int: ...
    @property
    def height(self) -> int: ...
    @property
    def pitch(self) -> int: ...
    @property
    def format(self) -> int: ...
    @property
    def palette(self) -> Palette | None: ...
    @palette.setter
    def palette(self, value: Palette | None) -> None: ...
    def convert(self, format: int) -> Surface: ...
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
    @property
    def format(self) -> int: ...
    @property
    def access(self) -> int: ...
    @property
    def blend_mode(self) -> int: ...
    @blend_mode.setter
    def blend_mode(self, value: int) -> None: ...
    @property
    def scale_mode(self) -> int: ...
    @scale_mode.setter
    def scale_mode(self, value: int) -> None: ...
    color_mod: _Converted[tuple[int, int, int], _ColorLike]
    @property
    def alpha_mod(self) -> int: ...
    @alpha_mod.setter
    def alpha_mod(self, value: int) -> None: ...
    def update(
        self, data: _Buffer, rect: _RectLike | None = None, pitch: int | None = None
    ) -> None: ...
    def lock(self, rect: _RectLike | None = None) -> AbstractContextManager[memoryview]: ...
    def close(self) -> None: ...
    def __enter__(self) -> Texture: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class DisplayMode(NamedTuple):
    display_id: int
    format: int
    width: int
    height: int
    pixel_density: float
    refresh_rate: float
    refresh_rate_numerator: int
    refresh_rate_denominator: int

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
    position: _Converted[_PointTuple, _PointLike]
    @property
    def minimum_size(self) -> tuple[int, int]: ...
    @minimum_size.setter
    def minimum_size(self, value: tuple[int, int]) -> None: ...
    @property
    def maximum_size(self) -> tuple[int, int]: ...
    @maximum_size.setter
    def maximum_size(self, value: tuple[int, int]) -> None: ...
    @property
    def opacity(self) -> float: ...
    @opacity.setter
    def opacity(self, value: float) -> None: ...
    @property
    def fullscreen(self) -> bool: ...
    @fullscreen.setter
    def fullscreen(self, value: bool) -> None: ...
    @property
    def resizable(self) -> bool: ...
    @resizable.setter
    def resizable(self, value: bool) -> None: ...
    @property
    def bordered(self) -> bool: ...
    @bordered.setter
    def bordered(self, value: bool) -> None: ...
    @property
    def mouse_grab(self) -> bool: ...
    @mouse_grab.setter
    def mouse_grab(self, value: bool) -> None: ...
    @property
    def keyboard_grab(self) -> bool: ...
    @keyboard_grab.setter
    def keyboard_grab(self, value: bool) -> None: ...
    def set_icon(self, surface: Surface) -> None: ...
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

TEXTUREACCESS_STATIC: int
TEXTUREACCESS_STREAMING: int
TEXTUREACCESS_TARGET: int
SCALEMODE_NEAREST: int
SCALEMODE_LINEAR: int
SCALEMODE_PIXELART: int
FLIP_NONE: int
FLIP_HORIZONTAL: int
FLIP_VERTICAL: int
FLIP_HORIZONTAL_AND_VERTICAL: int
LOGICAL_PRESENTATION_DISABLED: int
LOGICAL_PRESENTATION_STRETCH: int
LOGICAL_PRESENTATION_LETTERBOX: int
LOGICAL_PRESENTATION_OVERSCAN: int
LOGICAL_PRESENTATION_INTEGER_SCALE: int
RENDERER_VSYNC_DISABLED: int
RENDERER_VSYNC_ADAPTIVE: int
PIXELFORMAT_RGBA8888: int
PIXELFORMAT_ARGB8888: int
PIXELFORMAT_ABGR8888: int
PIXELFORMAT_BGRA8888: int
PIXELFORMAT_RGBA32: int
PIXELFORMAT_RGB24: int
PIXELFORMAT_UNKNOWN: int
PIXELFORMAT_INDEX1LSB: int
PIXELFORMAT_INDEX1MSB: int
PIXELFORMAT_INDEX2LSB: int
PIXELFORMAT_INDEX2MSB: int
PIXELFORMAT_INDEX4LSB: int
PIXELFORMAT_INDEX4MSB: int
PIXELFORMAT_INDEX8: int
PIXELFORMAT_RGB332: int
PIXELFORMAT_XRGB4444: int
PIXELFORMAT_ARGB4444: int
PIXELFORMAT_ARGB1555: int
PIXELFORMAT_RGB565: int
PIXELFORMAT_BGR565: int
PIXELFORMAT_BGR24: int
PIXELFORMAT_XRGB8888: int
PIXELFORMAT_XBGR8888: int
PIXELFORMAT_RGBX8888: int
PIXELFORMAT_ARGB2101010: int
PIXELFORMAT_RGBA128_FLOAT: int
PIXELFORMAT_ARGB32: int
PIXELFORMAT_BGRA32: int
PIXELFORMAT_ABGR32: int

class Palette:
    def __init__(self, ncolors: int) -> None: ...
    def __len__(self) -> int: ...
    def __getitem__(self, index: int) -> _ColorTuple: ...
    def __setitem__(self, index: int, color: _ColorLike) -> None: ...
    def __iter__(self) -> Iterator[_ColorTuple]: ...
    def set_colors(self, colors: Iterable[_ColorLike], first: int = 0) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> Palette: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class PixelFormatDetails:
    @property
    def format(self) -> int: ...
    @property
    def name(self) -> str: ...
    @property
    def bits_per_pixel(self) -> int: ...
    @property
    def bytes_per_pixel(self) -> int: ...
    @property
    def masks(self) -> tuple[int, int, int, int]: ...
    @property
    def bits(self) -> tuple[int, int, int, int]: ...
    @property
    def shifts(self) -> tuple[int, int, int, int]: ...
    @overload
    def map_rgba(self, color: _ColorLike, /, *, palette: Palette | None = None) -> int: ...
    @overload
    def map_rgba(
        self, r: int, g: int, b: int, a: int = 255, *, palette: Palette | None = None
    ) -> int: ...
    def get_rgba(self, pixel: int, palette: Palette | None = None) -> _ColorTuple: ...

def get_pixel_format_name(format: int) -> str: ...
def get_pixel_format_details(format: int) -> PixelFormatDetails: ...

class Renderer:
    def __init__(self, window: Window, name: str | None = None) -> None: ...
    draw_color: _Converted[_ColorTuple, _ColorLike]
    @overload
    def clear(self) -> None: ...
    @overload
    def clear(self, r: int, g: int, b: int, a: int = 255) -> None: ...
    @overload
    def clear(self, color: _ColorLike) -> None: ...
    def present(self) -> None: ...
    @overload
    def fill_rect(self, x: float, y: float, w: float, h: float) -> None: ...
    @overload
    def fill_rect(self, rect: _FRectLike) -> None: ...
    @overload
    def draw_rect(self, x: float, y: float, w: float, h: float) -> None: ...
    @overload
    def draw_rect(self, rect: _FRectLike) -> None: ...
    def create_texture_from_surface(self, surface: Surface) -> Texture: ...
    def create_texture(
        self,
        width: int,
        height: int,
        access: int = ...,
        format: int = ...,
    ) -> Texture: ...
    @property
    def blend_mode(self) -> int: ...
    @blend_mode.setter
    def blend_mode(self, value: int) -> None: ...
    clip_rect: _Converted[_RectTuple | None, _RectLike | None]
    viewport: _Converted[_RectTuple | None, _RectLike | None]
    scale: _Converted[_FPointTuple, _FPointLike]
    @property
    def logical_presentation(self) -> tuple[int, int, int] | None: ...
    @logical_presentation.setter
    def logical_presentation(self, value: Sequence[int] | None) -> None: ...
    @property
    def vsync(self) -> int: ...
    @vsync.setter
    def vsync(self, value: int) -> None: ...
    @property
    def target(self) -> Texture | None: ...
    @target.setter
    def target(self, value: Texture | None) -> None: ...
    @overload
    def draw_point(self, x: float, y: float) -> None: ...
    @overload
    def draw_point(self, point: _FPointLike) -> None: ...
    def draw_points(self, points: Iterable[_FPointLike]) -> None: ...
    @overload
    def draw_line(self, x1: float, y1: float, x2: float, y2: float) -> None: ...
    @overload
    def draw_line(self, start: _FPointLike, end: _FPointLike) -> None: ...
    def draw_lines(self, points: Iterable[_FPointLike]) -> None: ...
    def draw_geometry(
        self,
        vertices: Iterable[_VertexLike],
        indices: Iterable[int] | None = None,
        texture: Texture | None = None,
    ) -> None: ...
    def draw_texture(
        self,
        texture: Texture,
        x: float = 0.0,
        y: float = 0.0,
        w: float | None = None,
        h: float | None = None,
        src: _FRectLike | None = None,
    ) -> None: ...
    def draw_texture_rotated(
        self,
        texture: Texture,
        x: float = 0.0,
        y: float = 0.0,
        w: float | None = None,
        h: float | None = None,
        src: _FRectLike | None = None,
        angle: float = 0.0,
        center: _FPointLike | None = None,
        flip: int = ...,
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
        device_id: int = ...,
    ) -> None: ...
    @property
    def recording(self) -> bool: ...
    @property
    def frequency(self) -> int: ...
    @property
    def format(self) -> int: ...
    @property
    def channels(self) -> int: ...
    def queue(self, data: _Buffer) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> AudioDevice: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class AudioStream:
    def __init__(
        self,
        freq: int = 44100,
        format: int = AUDIO_S16SYS,
        channels: int = 2,
        output_freq: int | None = None,
        output_format: int | None = None,
        output_channels: int | None = None,
    ) -> None: ...
    @property
    def available(self) -> int: ...
    @property
    def gain(self) -> float: ...
    @gain.setter
    def gain(self, value: float) -> None: ...
    @property
    def paused(self) -> bool: ...
    @property
    def device(self) -> AudioDevice | None: ...
    @property
    def input_spec(self) -> tuple[int, int, int]: ...
    @property
    def output_spec(self) -> tuple[int, int, int]: ...
    def bind(self, device: AudioDevice) -> None: ...
    def unbind(self) -> None: ...
    def put_data(self, data: _Buffer) -> None: ...
    def get_data(self, size: int = -1) -> bytes: ...
    def flush(self) -> None: ...
    def clear(self) -> None: ...
    def pause(self) -> None: ...
    def resume(self) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> AudioStream: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

def get_audio_playback_devices() -> list[int]: ...
def get_audio_recording_devices() -> list[int]: ...
def get_audio_device_name(device_id: int) -> str: ...
def get_audio_device_format(device_id: int) -> tuple[int, int, int, int]: ...

class Joystick:
    def __init__(self, instance_id: int) -> None: ...
    @property
    def name(self) -> str: ...
    @property
    def num_axes(self) -> int: ...
    @property
    def num_buttons(self) -> int: ...
    @property
    def num_hats(self) -> int: ...
    @property
    def num_balls(self) -> int: ...
    @property
    def guid(self) -> _GUID: ...
    @property
    def vendor(self) -> int: ...
    @property
    def product(self) -> int: ...
    @property
    def power_info(self) -> _PowerInfo: ...
    @property
    def connection_state(self) -> int: ...
    @property
    def axes(self) -> Sequence[int]: ...
    @property
    def buttons(self) -> Sequence[bool]: ...
    def get_axis(self, axis: int) -> int: ...
    def get_button(self, button: int) -> bool: ...
    def get_hat(self, hat: int) -> int: ...
    def get_ball(self, ball: int) -> tuple[int, int]: ...
    def rumble(self, low_frequency: int, high_frequency: int, duration_ms: int) -> None: ...
    def rumble_triggers(self, left: int, right: int, duration_ms: int) -> None: ...
    def set_led(self, red: int, green: int, blue: int) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> Joystick: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Gamepad:
    def __init__(self, instance_id: int) -> None: ...
    @property
    def name(self) -> str: ...
    @property
    def guid(self) -> _GUID: ...
    @property
    def vendor(self) -> int: ...
    @property
    def product(self) -> int: ...
    @property
    def power_info(self) -> _PowerInfo: ...
    @property
    def connection_state(self) -> int: ...
    @property
    def mapping(self) -> str: ...
    @property
    def axes(self) -> Sequence[int]: ...
    @property
    def buttons(self) -> Sequence[bool]: ...
    def get_axis(self, axis: int) -> int: ...
    def get_button(self, button: int) -> bool: ...
    def rumble(self, low_frequency: int, high_frequency: int, duration_ms: int) -> None: ...
    def rumble_triggers(self, left: int, right: int, duration_ms: int) -> None: ...
    def set_led(self, red: int, green: int, blue: int) -> None: ...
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
KMOD_ALT: int
KMOD_CAPS: int
KMOD_CTRL: int
KMOD_GUI: int
KMOD_LALT: int
KMOD_LCTRL: int
KMOD_LEVEL5: int
KMOD_LGUI: int
KMOD_LSHIFT: int
KMOD_MODE: int
KMOD_NONE: int
KMOD_NUM: int
KMOD_RALT: int
KMOD_RCTRL: int
KMOD_RGUI: int
KMOD_RSHIFT: int
KMOD_SCROLL: int
KMOD_SHIFT: int
SCANCODE_0: int
SCANCODE_1: int
SCANCODE_2: int
SCANCODE_3: int
SCANCODE_4: int
SCANCODE_5: int
SCANCODE_6: int
SCANCODE_7: int
SCANCODE_8: int
SCANCODE_9: int
SCANCODE_A: int
SCANCODE_AC_BACK: int
SCANCODE_AC_BOOKMARKS: int
SCANCODE_AC_CLOSE: int
SCANCODE_AC_EXIT: int
SCANCODE_AC_FORWARD: int
SCANCODE_AC_HOME: int
SCANCODE_AC_NEW: int
SCANCODE_AC_OPEN: int
SCANCODE_AC_PRINT: int
SCANCODE_AC_PROPERTIES: int
SCANCODE_AC_REFRESH: int
SCANCODE_AC_SAVE: int
SCANCODE_AC_SEARCH: int
SCANCODE_AC_STOP: int
SCANCODE_AGAIN: int
SCANCODE_ALTERASE: int
SCANCODE_APOSTROPHE: int
SCANCODE_APPLICATION: int
SCANCODE_B: int
SCANCODE_BACKSLASH: int
SCANCODE_BACKSPACE: int
SCANCODE_C: int
SCANCODE_CALL: int
SCANCODE_CANCEL: int
SCANCODE_CAPSLOCK: int
SCANCODE_CHANNEL_DECREMENT: int
SCANCODE_CHANNEL_INCREMENT: int
SCANCODE_CLEAR: int
SCANCODE_CLEARAGAIN: int
SCANCODE_COMMA: int
SCANCODE_COPY: int
SCANCODE_CRSEL: int
SCANCODE_CURRENCYSUBUNIT: int
SCANCODE_CURRENCYUNIT: int
SCANCODE_CUT: int
SCANCODE_D: int
SCANCODE_DECIMALSEPARATOR: int
SCANCODE_DELETE: int
SCANCODE_DOWN: int
SCANCODE_E: int
SCANCODE_END: int
SCANCODE_ENDCALL: int
SCANCODE_EQUALS: int
SCANCODE_ESCAPE: int
SCANCODE_EXECUTE: int
SCANCODE_EXSEL: int
SCANCODE_F: int
SCANCODE_F1: int
SCANCODE_F10: int
SCANCODE_F11: int
SCANCODE_F12: int
SCANCODE_F13: int
SCANCODE_F14: int
SCANCODE_F15: int
SCANCODE_F16: int
SCANCODE_F17: int
SCANCODE_F18: int
SCANCODE_F19: int
SCANCODE_F2: int
SCANCODE_F20: int
SCANCODE_F21: int
SCANCODE_F22: int
SCANCODE_F23: int
SCANCODE_F24: int
SCANCODE_F3: int
SCANCODE_F4: int
SCANCODE_F5: int
SCANCODE_F6: int
SCANCODE_F7: int
SCANCODE_F8: int
SCANCODE_F9: int
SCANCODE_FIND: int
SCANCODE_FRONT: int
SCANCODE_G: int
SCANCODE_GRAVE: int
SCANCODE_H: int
SCANCODE_HELP: int
SCANCODE_HOME: int
SCANCODE_I: int
SCANCODE_INSERT: int
SCANCODE_INTERNATIONAL1: int
SCANCODE_INTERNATIONAL2: int
SCANCODE_INTERNATIONAL3: int
SCANCODE_INTERNATIONAL4: int
SCANCODE_INTERNATIONAL5: int
SCANCODE_INTERNATIONAL6: int
SCANCODE_INTERNATIONAL7: int
SCANCODE_INTERNATIONAL8: int
SCANCODE_INTERNATIONAL9: int
SCANCODE_J: int
SCANCODE_K: int
SCANCODE_KP_0: int
SCANCODE_KP_00: int
SCANCODE_KP_000: int
SCANCODE_KP_1: int
SCANCODE_KP_2: int
SCANCODE_KP_3: int
SCANCODE_KP_4: int
SCANCODE_KP_5: int
SCANCODE_KP_6: int
SCANCODE_KP_7: int
SCANCODE_KP_8: int
SCANCODE_KP_9: int
SCANCODE_KP_A: int
SCANCODE_KP_AMPERSAND: int
SCANCODE_KP_AT: int
SCANCODE_KP_B: int
SCANCODE_KP_BACKSPACE: int
SCANCODE_KP_BINARY: int
SCANCODE_KP_C: int
SCANCODE_KP_CLEAR: int
SCANCODE_KP_CLEARENTRY: int
SCANCODE_KP_COLON: int
SCANCODE_KP_COMMA: int
SCANCODE_KP_D: int
SCANCODE_KP_DBLAMPERSAND: int
SCANCODE_KP_DBLVERTICALBAR: int
SCANCODE_KP_DECIMAL: int
SCANCODE_KP_DIVIDE: int
SCANCODE_KP_E: int
SCANCODE_KP_ENTER: int
SCANCODE_KP_EQUALS: int
SCANCODE_KP_EQUALSAS400: int
SCANCODE_KP_EXCLAM: int
SCANCODE_KP_F: int
SCANCODE_KP_GREATER: int
SCANCODE_KP_HASH: int
SCANCODE_KP_HEXADECIMAL: int
SCANCODE_KP_LEFTBRACE: int
SCANCODE_KP_LEFTPAREN: int
SCANCODE_KP_LESS: int
SCANCODE_KP_MEMADD: int
SCANCODE_KP_MEMCLEAR: int
SCANCODE_KP_MEMDIVIDE: int
SCANCODE_KP_MEMMULTIPLY: int
SCANCODE_KP_MEMRECALL: int
SCANCODE_KP_MEMSTORE: int
SCANCODE_KP_MEMSUBTRACT: int
SCANCODE_KP_MINUS: int
SCANCODE_KP_MULTIPLY: int
SCANCODE_KP_OCTAL: int
SCANCODE_KP_PERCENT: int
SCANCODE_KP_PERIOD: int
SCANCODE_KP_PLUS: int
SCANCODE_KP_PLUSMINUS: int
SCANCODE_KP_POWER: int
SCANCODE_KP_RIGHTBRACE: int
SCANCODE_KP_RIGHTPAREN: int
SCANCODE_KP_SPACE: int
SCANCODE_KP_TAB: int
SCANCODE_KP_VERTICALBAR: int
SCANCODE_KP_XOR: int
SCANCODE_L: int
SCANCODE_LALT: int
SCANCODE_LANG1: int
SCANCODE_LANG2: int
SCANCODE_LANG3: int
SCANCODE_LANG4: int
SCANCODE_LANG5: int
SCANCODE_LANG6: int
SCANCODE_LANG7: int
SCANCODE_LANG8: int
SCANCODE_LANG9: int
SCANCODE_LCTRL: int
SCANCODE_LEFT: int
SCANCODE_LEFTBRACKET: int
SCANCODE_LGUI: int
SCANCODE_LSHIFT: int
SCANCODE_M: int
SCANCODE_MEDIA_EJECT: int
SCANCODE_MEDIA_FAST_FORWARD: int
SCANCODE_MEDIA_NEXT_TRACK: int
SCANCODE_MEDIA_PAUSE: int
SCANCODE_MEDIA_PLAY: int
SCANCODE_MEDIA_PLAY_PAUSE: int
SCANCODE_MEDIA_PREVIOUS_TRACK: int
SCANCODE_MEDIA_RECORD: int
SCANCODE_MEDIA_REWIND: int
SCANCODE_MEDIA_SELECT: int
SCANCODE_MEDIA_STOP: int
SCANCODE_MENU: int
SCANCODE_MINUS: int
SCANCODE_MODE: int
SCANCODE_MUTE: int
SCANCODE_N: int
SCANCODE_NONUSBACKSLASH: int
SCANCODE_NONUSHASH: int
SCANCODE_NUMLOCKCLEAR: int
SCANCODE_O: int
SCANCODE_OPER: int
SCANCODE_OUT: int
SCANCODE_P: int
SCANCODE_PAGEDOWN: int
SCANCODE_PAGEUP: int
SCANCODE_PASTE: int
SCANCODE_PAUSE: int
SCANCODE_PERIOD: int
SCANCODE_POWER: int
SCANCODE_PRINTSCREEN: int
SCANCODE_PRIOR: int
SCANCODE_Q: int
SCANCODE_R: int
SCANCODE_RALT: int
SCANCODE_RCTRL: int
SCANCODE_RETURN: int
SCANCODE_RETURN2: int
SCANCODE_RGUI: int
SCANCODE_RIGHT: int
SCANCODE_RIGHTBRACKET: int
SCANCODE_RSHIFT: int
SCANCODE_S: int
SCANCODE_SCROLLLOCK: int
SCANCODE_SELECT: int
SCANCODE_SEMICOLON: int
SCANCODE_SEPARATOR: int
SCANCODE_SLASH: int
SCANCODE_SLEEP: int
SCANCODE_SOFTLEFT: int
SCANCODE_SOFTRIGHT: int
SCANCODE_SPACE: int
SCANCODE_STOP: int
SCANCODE_SYSREQ: int
SCANCODE_T: int
SCANCODE_TAB: int
SCANCODE_THOUSANDSSEPARATOR: int
SCANCODE_U: int
SCANCODE_UNDO: int
SCANCODE_UNKNOWN: int
SCANCODE_UP: int
SCANCODE_V: int
SCANCODE_VOLUMEDOWN: int
SCANCODE_VOLUMEUP: int
SCANCODE_W: int
SCANCODE_WAKE: int
SCANCODE_X: int
SCANCODE_Y: int
SCANCODE_Z: int

class IOStream:
    @classmethod
    def from_file(cls, path: str | os.PathLike[str], mode: str = "rb") -> IOStream: ...
    @classmethod
    def from_bytes(cls, buf: _Buffer) -> IOStream: ...
    @property
    def closed(self) -> bool: ...
    def read(self, size: int = -1) -> bytes: ...
    def readinto(self, buffer: _Buffer) -> int: ...
    def write(self, data: _Buffer) -> int: ...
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
    def write_async(self, queue: AsyncIOQueue, data: _Buffer, offset: int, token: int) -> None: ...
    def close_async(self, queue: AsyncIOQueue, token: int) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> AsyncIO: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

def asyncio_load_file(queue: AsyncIOQueue, path: str | os.PathLike[str], token: int) -> None: ...
