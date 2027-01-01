"""Pythonic bindings for SDL3 camera capture (SDL_camera.h)."""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
from typing import TYPE_CHECKING

from . import (
    CAMERA_POSITION_BACK_FACING,
    CAMERA_POSITION_FRONT_FACING,
    CAMERA_POSITION_UNKNOWN,
    camera_get_ids,
)
from . import NativeCamera as _NativeCamera

if TYPE_CHECKING:
    from types import TracebackType


class CameraPosition(IntEnum):
    """Position of a camera in relation to the system device."""

    UNKNOWN = CAMERA_POSITION_UNKNOWN
    FRONT_FACING = CAMERA_POSITION_FRONT_FACING
    BACK_FACING = CAMERA_POSITION_BACK_FACING


@dataclass(frozen=True)
class CameraInfo:
    """Immutable snapshot of metadata for a connected camera."""

    id: int
    name: str
    position: CameraPosition


class Camera:
    """Open SDL3 camera handle with Pythonic enum typing and context manager support."""

    def __init__(self, instance_id: int) -> None:
        self._raw = _NativeCamera(instance_id)

    @property
    def id(self) -> int:
        return self._raw.id

    @property
    def name(self) -> str:
        return self._raw.name

    @property
    def position(self) -> CameraPosition:
        return CameraPosition(self._raw.position)

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> Camera:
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
            return "<Camera (closed)>"
        return f"<Camera id={self.id} name={self.name!r} position={self.position.name}>"


def get_ids() -> list[int]:
    """Return instance IDs of currently connected cameras."""
    return list(camera_get_ids())


def list_cameras() -> list[CameraInfo]:
    """Return metadata snapshots for all connected cameras without keeping handles open."""
    infos: list[CameraInfo] = []
    for camera_id in get_ids():
        with Camera(camera_id) as cam:
            infos.append(
                CameraInfo(
                    id=cam.id,
                    name=cam.name,
                    position=cam.position,
                )
            )
    return infos


__all__: list[str] = [
    "Camera",
    "CameraInfo",
    "CameraPosition",
    "get_ids",
    "list_cameras",
]
