from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum
from types import TracebackType

class CameraPosition(IntEnum):
    UNKNOWN = 0
    FRONT_FACING = 1
    BACK_FACING = 2

@dataclass(frozen=True)
class CameraInfo:
    id: int
    name: str
    position: CameraPosition

class Camera:
    def __init__(self, instance_id: int) -> None: ...
    @property
    def id(self) -> int: ...
    @property
    def name(self) -> str: ...
    @property
    def position(self) -> CameraPosition: ...
    @property
    def is_closed(self) -> bool: ...
    def close(self) -> None: ...
    def __enter__(self) -> Camera: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None: ...
    def __repr__(self) -> str: ...

def get_ids() -> list[int]: ...
def list_cameras() -> list[CameraInfo]: ...
