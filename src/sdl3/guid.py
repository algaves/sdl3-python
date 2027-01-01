"""Pythonic bindings for SDL3 GUID helpers (SDL_guid.h)."""

from __future__ import annotations

from . import guid_from_string, guid_to_string

_GUID_SIZE = 16


class GUID:
    """Immutable 128-bit SDL3 GUID."""

    __slots__ = ("_data",)

    def __init__(self, data: bytes) -> None:
        raw = bytes(data)
        if len(raw) != _GUID_SIZE:
            raise ValueError(f"GUID data must be exactly {_GUID_SIZE} bytes, got {len(raw)}")
        self._data = raw

    @classmethod
    def from_bytes(cls, data: bytes) -> GUID:
        """Create a GUID from exactly 16 raw bytes."""
        return cls(data)

    @classmethod
    def from_string(cls, hex_str: str) -> GUID:
        """Parse a GUID from its hexadecimal string representation."""
        return cls(guid_from_string(hex_str))

    def to_bytes(self) -> bytes:
        """Return the underlying 16-byte representation."""
        return self._data

    def __str__(self) -> str:
        return guid_to_string(self._data)

    def __eq__(self, other: object) -> bool:
        if not isinstance(other, GUID):
            return NotImplemented
        return self._data == other._data

    def __hash__(self) -> int:
        return hash(self._data)

    def __repr__(self) -> str:
        return f"GUID({str(self)!r})"


__all__: list[str] = ["GUID"]
