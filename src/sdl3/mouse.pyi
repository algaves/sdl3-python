from __future__ import annotations

import builtins
from dataclasses import dataclass
from enum import IntEnum
from types import TracebackType

from . import Surface, Window

class MouseButton(IntEnum):
    LEFT = 1
    MIDDLE = 2
    RIGHT = 3
    X1 = 4
    X2 = 5

class SystemCursor(IntEnum):
    DEFAULT = 0
    TEXT = 1
    WAIT = 2
    CROSSHAIR = 3
    PROGRESS = 4
    NWSE_RESIZE = 5
    NESW_RESIZE = 6
    EW_RESIZE = 7
    NS_RESIZE = 8
    MOVE = 9
    NOT_ALLOWED = 10
    POINTER = 11

@dataclass(frozen=True)
class MouseState:
    buttons: int
    x: float
    y: float
    def is_pressed(self, button: MouseButton | int) -> bool: ...

class Cursor:
    @classmethod
    def from_system(cls, cursor_id: SystemCursor | int) -> Cursor: ...
    @classmethod
    def from_color(cls, surface: Surface, hot_x: int = 0, hot_y: int = 0) -> Cursor: ...
    @property
    def is_closed(self) -> bool: ...
    def set(self) -> None: ...
    def close(self) -> None: ...
    def __enter__(self) -> Cursor: ...
    def __exit__(
        self,
        exc_type: builtins.type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None: ...
    def __repr__(self) -> str: ...

def state() -> MouseState: ...
def global_state() -> MouseState: ...
def relative_state() -> MouseState: ...
def warp(window: Window, x: float, y: float) -> None: ...
def warp_global(x: float, y: float) -> None: ...
def show() -> None: ...
def hide() -> None: ...
def is_visible() -> bool: ...
