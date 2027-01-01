from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum, IntFlag

class TouchDeviceType(IntEnum):
    INVALID = -1
    DIRECT = 0
    INDIRECT_ABSOLUTE = 1
    INDIRECT_RELATIVE = 2

class PenInputFlags(IntFlag):
    DOWN = 1
    BUTTON_1 = 2
    BUTTON_2 = 4
    BUTTON_3 = 8
    BUTTON_4 = 16
    BUTTON_5 = 32
    ERASER_TIP = 1073741824

class PenAxis(IntEnum):
    PRESSURE = 0
    XTILT = 1
    YTILT = 2
    DISTANCE = 3
    ROTATION = 4
    SLIDER = 5
    TANGENTIAL_PRESSURE = 6

@dataclass(frozen=True)
class TouchDevice:
    id: int
    name: str
    type: TouchDeviceType

@dataclass(frozen=True)
class Finger:
    id: int
    x: float
    y: float
    pressure: float

def devices() -> list[TouchDevice]: ...
def fingers(touch_id: int) -> list[Finger]: ...
