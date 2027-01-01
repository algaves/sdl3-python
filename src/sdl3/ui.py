"""Pythonic bindings for SDL3 UI helpers (message boxes and system tray support)."""

from __future__ import annotations

from enum import IntEnum
from typing import TYPE_CHECKING

from . import (
    MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT,
    MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT,
    MESSAGEBOX_ERROR,
    MESSAGEBOX_INFORMATION,
    MESSAGEBOX_WARNING,
    ui_message_box,
    ui_tray_supported,
)

if TYPE_CHECKING:
    from . import Window


class MessageBoxFlag(IntEnum):
    """Flags controlling the appearance and button layout of SDL3 message boxes."""

    ERROR = MESSAGEBOX_ERROR
    WARNING = MESSAGEBOX_WARNING
    INFORMATION = MESSAGEBOX_INFORMATION
    BUTTONS_LEFT_TO_RIGHT = MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT
    BUTTONS_RIGHT_TO_LEFT = MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT


def message_box(
    flags: MessageBoxFlag | int,
    title: str,
    message: str,
    window: Window | None = None,
) -> None:
    """Display a simple modal message box."""
    ui_message_box(int(flags), title, message, window)


def tray_supported() -> bool:
    """Return True if system tray APIs are supported on this platform."""
    return ui_tray_supported()


__all__: list[str] = [
    "MessageBoxFlag",
    "message_box",
    "tray_supported",
]
