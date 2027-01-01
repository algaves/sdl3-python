from __future__ import annotations

import builtins
from dataclasses import dataclass
from enum import IntEnum
from types import TracebackType

STANDARD_GRAVITY: float

class SensorType(IntEnum):
    INVALID = -1
    UNKNOWN = 0
    ACCEL = 1
    GYRO = 2
    ACCEL_L = 3
    GYRO_L = 4
    ACCEL_R = 5
    GYRO_R = 6

@dataclass(frozen=True)
class SensorInfo:
    id: int
    name: str
    type: SensorType
    non_portable_type: int

class Sensor:
    def __init__(self, instance_id: int) -> None: ...
    @property
    def id(self) -> int: ...
    @property
    def name(self) -> str: ...
    @property
    def type(self) -> SensorType: ...
    @property
    def non_portable_type(self) -> int: ...
    @property
    def is_closed(self) -> bool: ...
    @property
    def data(self) -> tuple[float, ...]: ...
    def read(self, num_values: int = 3) -> tuple[float, ...]: ...
    def close(self) -> None: ...
    def __enter__(self) -> Sensor: ...
    def __exit__(
        self,
        exc_type: builtins.type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None: ...
    def __repr__(self) -> str: ...

def get_ids() -> list[int]: ...
def update() -> None: ...
def list_sensors() -> list[SensorInfo]: ...
