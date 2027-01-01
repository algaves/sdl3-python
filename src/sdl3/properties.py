"""Pythonic bindings for SDL3 properties sets (SDL_properties.h)."""

from __future__ import annotations

from enum import IntEnum
from typing import TYPE_CHECKING, Any, MutableMapping

from . import (
    PROPERTY_TYPE_BOOLEAN,
    PROPERTY_TYPE_FLOAT,
    PROPERTY_TYPE_INVALID,
    PROPERTY_TYPE_NUMBER,
    PROPERTY_TYPE_POINTER,
    PROPERTY_TYPE_STRING,
    NativeProperties,
)

if TYPE_CHECKING:
    from collections.abc import Iterator
    from types import TracebackType


class PropertyType(IntEnum):
    """Value types stored in an SDL3 property set."""

    INVALID = PROPERTY_TYPE_INVALID
    POINTER = PROPERTY_TYPE_POINTER
    STRING = PROPERTY_TYPE_STRING
    NUMBER = PROPERTY_TYPE_NUMBER
    FLOAT = PROPERTY_TYPE_FLOAT
    BOOLEAN = PROPERTY_TYPE_BOOLEAN


class Properties(MutableMapping[str, Any]):
    """Mutable mapping backed by an SDL3 property set."""

    def __init__(self) -> None:
        self._raw = NativeProperties()

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> Properties:
        return self

    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None:
        self.close()

    def prop_type(self, name: str) -> PropertyType:
        return PropertyType(self._raw.prop_type(name))

    def set_string(self, name: str, value: str | None) -> None:
        self._raw.set_string(name, value)

    def get_string(self, name: str, default: str = "") -> str:
        return self._raw.get_string(name, default)

    def set_number(self, name: str, value: int) -> None:
        self._raw.set_number(name, value)

    def get_number(self, name: str, default: int = 0) -> int:
        return self._raw.get_number(name, default)

    def set_float(self, name: str, value: float) -> None:
        self._raw.set_float(name, value)

    def get_float(self, name: str, default: float = 0.0) -> float:
        return self._raw.get_float(name, default)

    def set_bool(self, name: str, value: bool) -> None:
        self._raw.set_bool(name, value)

    def get_bool(self, name: str, default: bool = False) -> bool:
        return self._raw.get_bool(name, default)

    def __contains__(self, key: object) -> bool:
        if not isinstance(key, str):
            return False
        return self._raw.has(key)

    def __getitem__(self, key: str) -> Any:
        ptype = self._raw.prop_type(key)
        if ptype == PROPERTY_TYPE_STRING:
            return self._raw.get_string(key)
        if ptype == PROPERTY_TYPE_NUMBER:
            return self._raw.get_number(key)
        if ptype == PROPERTY_TYPE_FLOAT:
            return self._raw.get_float(key)
        if ptype == PROPERTY_TYPE_BOOLEAN:
            return self._raw.get_bool(key)
        raise KeyError(key)

    def __setitem__(self, key: str, value: Any) -> None:
        # Check bool before int since bool subclasses int in Python.
        if isinstance(value, bool):
            self._raw.set_bool(key, value)
        elif isinstance(value, int):
            self._raw.set_number(key, value)
        elif isinstance(value, float):
            self._raw.set_float(key, value)
        elif isinstance(value, str):
            self._raw.set_string(key, value)
        else:
            raise TypeError(f"Unsupported property value type: {type(value).__name__}")

    def __delitem__(self, key: str) -> None:
        if not self._raw.has(key):
            raise KeyError(key)
        self._raw.clear_prop(key)

    def __iter__(self) -> Iterator[str]:
        return iter(self._raw.keys())

    def __len__(self) -> int:
        return len(self._raw.keys())

    def __repr__(self) -> str:
        if self.is_closed:
            return "<Properties (closed)>"
        return f"<Properties {dict(self)!r}>"


__all__: list[str] = [
    "Properties",
    "PropertyType",
]
