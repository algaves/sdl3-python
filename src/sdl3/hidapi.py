"""Pythonic bindings for SDL3 HIDAPI (SDL_hidapi.h)."""

from __future__ import annotations

from dataclasses import dataclass
from typing import TYPE_CHECKING

from . import NativeHidDevice as _NativeHidDevice
from . import hid_enumerate, hid_exit, hid_init

if TYPE_CHECKING:
    from types import TracebackType


@dataclass(frozen=True)
class HidDeviceInfo:
    """Immutable snapshot of metadata for an enumerated HID device."""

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


def init() -> None:
    """Initialize the HIDAPI library."""
    hid_init()


def exit() -> None:
    """Finalize the HIDAPI library."""
    hid_exit()


def enumerate(vendor_id: int = 0, product_id: int = 0) -> list[HidDeviceInfo]:
    """Enumerate connected HID devices matching the optional vendor/product IDs."""
    raw_list = hid_enumerate(vendor_id, product_id)
    return [
        HidDeviceInfo(
            path=str(item["path"]),
            vendor_id=int(item["vendor_id"]),  # type: ignore[arg-type]
            product_id=int(item["product_id"]),  # type: ignore[arg-type]
            serial_number=str(item["serial_number"]) if item["serial_number"] is not None else None,
            release_number=int(item["release_number"]),  # type: ignore[arg-type]
            manufacturer_string=(
                str(item["manufacturer_string"])
                if item["manufacturer_string"] is not None
                else None
            ),
            product_string=(
                str(item["product_string"]) if item["product_string"] is not None else None
            ),
            usage_page=int(item["usage_page"]),  # type: ignore[arg-type]
            usage=int(item["usage"]),  # type: ignore[arg-type]
            interface_number=int(item["interface_number"]),  # type: ignore[arg-type]
            bus_type=int(item["bus_type"]),  # type: ignore[arg-type]
        )
        for item in raw_list
    ]


class HidDevice:
    """Open SDL3 HIDAPI device handle using composition."""

    def __init__(self, _raw: _NativeHidDevice) -> None:
        self._raw = _raw

    @classmethod
    def open(
        cls,
        vendor_id: int,
        product_id: int,
        serial: str | None = None,
    ) -> HidDevice:
        """Open a HID device by vendor ID, product ID, and optional serial number."""
        return cls(_NativeHidDevice.open(vendor_id, product_id, serial))

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def read(self, length: int, timeout_ms: int = -1) -> bytes:
        """Read up to ``length`` bytes from the device."""
        return self._raw.read(length, timeout_ms)

    def write(self, data: bytes) -> int:
        """Write an output report to the device and return bytes written."""
        return self._raw.write(data)

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> HidDevice:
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
            return "<HidDevice (closed)>"
        return "<HidDevice (open)>"


__all__: list[str] = [
    "HidDevice",
    "HidDeviceInfo",
    "enumerate",
    "exit",
    "init",
]
