"""Pythonic bindings for SDL3 mouse and cursor APIs (SDL_mouse.h)."""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
from typing import TYPE_CHECKING

from . import (
    MOUSE_BUTTON_LEFT,
    MOUSE_BUTTON_MIDDLE,
    MOUSE_BUTTON_RIGHT,
    MOUSE_BUTTON_X1,
    MOUSE_BUTTON_X2,
    SYSTEM_CURSOR_CROSSHAIR,
    SYSTEM_CURSOR_DEFAULT,
    SYSTEM_CURSOR_EW_RESIZE,
    SYSTEM_CURSOR_MOVE,
    SYSTEM_CURSOR_NESW_RESIZE,
    SYSTEM_CURSOR_NOT_ALLOWED,
    SYSTEM_CURSOR_NS_RESIZE,
    SYSTEM_CURSOR_NWSE_RESIZE,
    SYSTEM_CURSOR_POINTER,
    SYSTEM_CURSOR_PROGRESS,
    SYSTEM_CURSOR_TEXT,
    SYSTEM_CURSOR_WAIT,
    mouse_create_color_cursor,
    mouse_create_system_cursor,
    mouse_get_global_state,
    mouse_get_relative_state,
    mouse_get_state,
    mouse_hide,
    mouse_is_visible,
    mouse_show,
    mouse_warp,
    mouse_warp_global,
)
from . import Cursor as _NativeCursor

if TYPE_CHECKING:
    from types import TracebackType

    from . import Surface, Window


class MouseButton(IntEnum):
    """Mouse button indices exposed by SDL3."""

    LEFT = MOUSE_BUTTON_LEFT
    MIDDLE = MOUSE_BUTTON_MIDDLE
    RIGHT = MOUSE_BUTTON_RIGHT
    X1 = MOUSE_BUTTON_X1
    X2 = MOUSE_BUTTON_X2


class SystemCursor(IntEnum):
    """System cursor types for SDL3."""

    DEFAULT = SYSTEM_CURSOR_DEFAULT
    TEXT = SYSTEM_CURSOR_TEXT
    WAIT = SYSTEM_CURSOR_WAIT
    CROSSHAIR = SYSTEM_CURSOR_CROSSHAIR
    PROGRESS = SYSTEM_CURSOR_PROGRESS
    NWSE_RESIZE = SYSTEM_CURSOR_NWSE_RESIZE
    NESW_RESIZE = SYSTEM_CURSOR_NESW_RESIZE
    EW_RESIZE = SYSTEM_CURSOR_EW_RESIZE
    NS_RESIZE = SYSTEM_CURSOR_NS_RESIZE
    MOVE = SYSTEM_CURSOR_MOVE
    NOT_ALLOWED = SYSTEM_CURSOR_NOT_ALLOWED
    POINTER = SYSTEM_CURSOR_POINTER


@dataclass(frozen=True)
class MouseState:
    """Snapshot of mouse button mask and cursor coordinates."""

    buttons: int
    x: float
    y: float

    def is_pressed(self, button: MouseButton | int) -> bool:
        """Return True if the given mouse button is pressed in this state."""
        return bool(self.buttons & (1 << (int(button) - 1)))


class Cursor:
    """SDL3 mouse cursor handle with Pythonic lifecycle management."""

    def __init__(self, _raw: _NativeCursor) -> None:
        self._raw = _raw

    @classmethod
    def from_system(cls, cursor_id: SystemCursor | int) -> Cursor:
        """Create a system cursor."""
        return cls(mouse_create_system_cursor(int(cursor_id)))

    @classmethod
    def from_color(cls, surface: Surface, hot_x: int = 0, hot_y: int = 0) -> Cursor:
        """Create a color cursor from a Surface."""
        return cls(mouse_create_color_cursor(surface, hot_x, hot_y))

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def set(self) -> None:
        """Set this cursor as the active cursor."""
        self._raw.set()

    def close(self) -> None:
        """Destroy the cursor handle."""
        self._raw.close()

    def __enter__(self) -> Cursor:
        return self

    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None:
        self.close()

    def __repr__(self) -> str:
        if self.is_closed:
            return "<Cursor (closed)>"
        return "<Cursor (open)>"


def state() -> MouseState:
    """Return the current mouse state relative to the focus window."""
    buttons, x, y = mouse_get_state()
    return MouseState(buttons=buttons, x=x, y=y)


def global_state() -> MouseState:
    """Return the current mouse state relative to the desktop."""
    buttons, x, y = mouse_get_global_state()
    return MouseState(buttons=buttons, x=x, y=y)


def relative_state() -> MouseState:
    """Return the mouse button mask and relative motion since the last call."""
    buttons, dx, dy = mouse_get_relative_state()
    return MouseState(buttons=buttons, x=dx, y=dy)


def warp(window: Window, x: float, y: float) -> None:
    """Move the mouse cursor to (x, y) within window."""
    mouse_warp(window, x, y)


def warp_global(x: float, y: float) -> None:
    """Move the mouse cursor to global desktop coordinates (x, y)."""
    mouse_warp_global(x, y)


def show() -> None:
    """Show the mouse cursor."""
    mouse_show()


def hide() -> None:
    """Hide the mouse cursor."""
    mouse_hide()


def is_visible() -> bool:
    """Return True if the mouse cursor is currently visible."""
    return mouse_is_visible()


__all__: list[str] = [
    "Cursor",
    "MouseButton",
    "MouseState",
    "SystemCursor",
    "global_state",
    "hide",
    "is_visible",
    "relative_state",
    "show",
    "state",
    "warp",
    "warp_global",
]
