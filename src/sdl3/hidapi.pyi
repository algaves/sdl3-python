from __future__ import annotations

from dataclasses import dataclass
from types import TracebackType

@dataclass(frozen=True)
class HidDeviceInfo:
    path: str
    vendor_id: int
    product_id: int
    serial_number: str | None
    release_number: int
    manufacturer_string: str | None
    product_string: str | None
    usage_page: int
    usage: int
    interface_number: int
    bus_type: int

class HidDevice:
    @classmethod
    def open(
        cls,
        vendor_id: int,
        product_id: int,
        serial: str | None = None,
    ) -> HidDevice: ...
    @property
    def is_closed(self) -> bool: ...
    def read(self, length: int, timeout_ms: int = -1) -> bytes: ...
    def write(self, data: bytes) -> int: ...
    def close(self) -> None: ...
    def __enter__(self) -> HidDevice: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None: ...
    def __repr__(self) -> str: ...

def init() -> None: ...
def exit() -> None: ...
def enumerate(vendor_id: int = 0, product_id: int = 0) -> list[HidDeviceInfo]: ...
