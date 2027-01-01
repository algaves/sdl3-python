"""Pythonic bindings for SDL3 dynamic library loading (SDL_loadso.h)."""

from __future__ import annotations

from typing import TYPE_CHECKING

from . import NativeSharedObject as _NativeSharedObject

if TYPE_CHECKING:
    from types import TracebackType


class SharedObject:
    """Handle to a dynamically loaded shared library."""

    def __init__(self, path: str) -> None:
        self._raw = _NativeSharedObject(path)

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def load_function(self, name: str) -> int:
        """Return the raw address of an exported function symbol as an int."""
        return self._raw.load_function(name)

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> SharedObject:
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
            return "<SharedObject (closed)>"
        return "<SharedObject (open)>"


__all__: list[str] = ["SharedObject"]
