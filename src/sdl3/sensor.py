"""Pythonic bindings for SDL3 motion sensors (SDL_sensor.h)."""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
from typing import TYPE_CHECKING

from . import (
    SENSOR_ACCEL,
    SENSOR_ACCEL_L,
    SENSOR_ACCEL_R,
    SENSOR_GYRO,
    SENSOR_GYRO_L,
    SENSOR_GYRO_R,
    SENSOR_INVALID,
    SENSOR_UNKNOWN,
    STANDARD_GRAVITY,
    sensor_get_ids,
    sensor_update,
)
from . import Sensor as _NativeSensor

if TYPE_CHECKING:
    from types import TracebackType


class SensorType(IntEnum):
    """Types of motion sensors exposed by SDL3."""

    INVALID = SENSOR_INVALID
    UNKNOWN = SENSOR_UNKNOWN
    ACCEL = SENSOR_ACCEL
    GYRO = SENSOR_GYRO
    ACCEL_L = SENSOR_ACCEL_L
    GYRO_L = SENSOR_GYRO_L
    ACCEL_R = SENSOR_ACCEL_R
    GYRO_R = SENSOR_GYRO_R


@dataclass(frozen=True)
class SensorInfo:
    """Immutable snapshot of metadata for a connected sensor."""

    id: int
    name: str
    type: SensorType
    non_portable_type: int


class Sensor:
    """Open SDL3 motion sensor with Pythonic enum typing and properties."""

    def __init__(self, instance_id: int) -> None:
        self._raw = _NativeSensor(instance_id)

    @property
    def id(self) -> int:
        return self._raw.id

    @property
    def name(self) -> str:
        return self._raw.name

    @property
    def type(self) -> SensorType:
        return SensorType(self._raw.type)

    @property
    def non_portable_type(self) -> int:
        return self._raw.non_portable_type

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    @property
    def data(self) -> tuple[float, ...]:
        return self._raw.data

    def read(self, num_values: int = 3) -> tuple[float, ...]:
        return self._raw.read(num_values)

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> Sensor:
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
            return "<Sensor (closed)>"
        return f"<Sensor id={self.id} name={self.name!r} type={self.type.name}>"


def get_ids() -> list[int]:
    """Return the instance IDs of currently connected sensors."""
    return list(sensor_get_ids())


def update() -> None:
    """Update the current state of open sensors."""
    sensor_update()


def list_sensors() -> list[SensorInfo]:
    """Return metadata snapshots for all connected sensors without keeping handles open."""
    infos: list[SensorInfo] = []
    for sensor_id in get_ids():
        with Sensor(sensor_id) as dev:
            infos.append(
                SensorInfo(
                    id=dev.id,
                    name=dev.name,
                    type=dev.type,
                    non_portable_type=dev.non_portable_type,
                )
            )
    return infos


__all__: list[str] = [
    "STANDARD_GRAVITY",
    "Sensor",
    "SensorInfo",
    "SensorType",
    "get_ids",
    "list_sensors",
    "update",
]
