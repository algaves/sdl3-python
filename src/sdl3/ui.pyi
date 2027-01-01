from __future__ import annotations

from enum import IntEnum

from . import Window

class MessageBoxFlag(IntEnum):
    ERROR = 0x10
    WARNING = 0x20
    INFORMATION = 0x40
    BUTTONS_LEFT_TO_RIGHT = 0x80
    BUTTONS_RIGHT_TO_LEFT = 0x100

def message_box(
    flags: MessageBoxFlag | int,
    title: str,
    message: str,
    window: Window | None = None,
) -> None: ...
def tray_supported() -> bool: ...
