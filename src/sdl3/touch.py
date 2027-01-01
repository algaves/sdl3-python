"""Pythonic bindings for SDL3 touch and pen input constants/APIs (SDL_touch.h, SDL_pen.h)."""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum, IntFlag

from . import (
    PEN_AXIS_DISTANCE,
    PEN_AXIS_PRESSURE,
    PEN_AXIS_ROTATION,
    PEN_AXIS_SLIDER,
    PEN_AXIS_TANGENTIAL_PRESSURE,
    PEN_AXIS_XTILT,
    PEN_AXIS_YTILT,
    PEN_INPUT_BUTTON_1,
    PEN_INPUT_BUTTON_2,
    PEN_INPUT_BUTTON_3,
    PEN_INPUT_BUTTON_4,
    PEN_INPUT_BUTTON_5,
    PEN_INPUT_DOWN,
    PEN_INPUT_ERASER_TIP,
    TOUCH_DEVICE_DIRECT,
    TOUCH_DEVICE_INDIRECT_ABSOLUTE,
    TOUCH_DEVICE_INDIRECT_RELATIVE,
    TOUCH_DEVICE_INVALID,
    touch_get_devices,
    touch_get_fingers,
)


class TouchDeviceType(IntEnum):
    """Types of touch input devices exposed by SDL3."""

    INVALID = TOUCH_DEVICE_INVALID
    DIRECT = TOUCH_DEVICE_DIRECT
    INDIRECT_ABSOLUTE = TOUCH_DEVICE_INDIRECT_ABSOLUTE
    INDIRECT_RELATIVE = TOUCH_DEVICE_INDIRECT_RELATIVE


class PenInputFlags(IntFlag):
    """Bitmask flags describing pen/stylus input state."""

    DOWN = PEN_INPUT_DOWN
    BUTTON_1 = PEN_INPUT_BUTTON_1
    BUTTON_2 = PEN_INPUT_BUTTON_2
    BUTTON_3 = PEN_INPUT_BUTTON_3
    BUTTON_4 = PEN_INPUT_BUTTON_4
    BUTTON_5 = PEN_INPUT_BUTTON_5
    ERASER_TIP = PEN_INPUT_ERASER_TIP


class PenAxis(IntEnum):
    """Pen axis indices exposed by SDL3."""

    PRESSURE = PEN_AXIS_PRESSURE
    XTILT = PEN_AXIS_XTILT
    YTILT = PEN_AXIS_YTILT
    DISTANCE = PEN_AXIS_DISTANCE
    ROTATION = PEN_AXIS_ROTATION
    SLIDER = PEN_AXIS_SLIDER
    TANGENTIAL_PRESSURE = PEN_AXIS_TANGENTIAL_PRESSURE


@dataclass(frozen=True)
class TouchDevice:
    """Metadata for a connected touch device."""

    id: int
    name: str
    type: TouchDeviceType


@dataclass(frozen=True)
class Finger:
    """Snapshot of an active touch finger."""

    id: int
    x: float
    y: float
    pressure: float


def devices() -> list[TouchDevice]:
    """Return metadata for all currently connected touch devices."""
    return [
        TouchDevice(id=tid, name=name, type=TouchDeviceType(dtype))
        for tid, name, dtype in touch_get_devices()
    ]


def fingers(touch_id: int) -> list[Finger]:
    """Return currently active fingers for the given touch device ID."""
    return [
        Finger(id=fid, x=x, y=y, pressure=pressure)
        for fid, x, y, pressure in touch_get_fingers(touch_id)
    ]


__all__: list[str] = [
    "Finger",
    "PenAxis",
    "PenInputFlags",
    "TouchDevice",
    "TouchDeviceType",
    "devices",
    "fingers",
]
