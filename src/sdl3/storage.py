"""Pythonic bindings for SDL3 abstract storage (SDL_storage.h)."""

from __future__ import annotations

import os
from typing import TYPE_CHECKING, Union

from . import NativeStorage, storage_open_file, storage_open_title, storage_open_user

if TYPE_CHECKING:
    from types import TracebackType

    PathLikeStr = Union[os.PathLike[str], str]


class Storage:
    """Abstract SDL3 storage container backed by title, user, or local storage."""

    def __init__(self, raw: NativeStorage) -> None:
        self._raw = raw

    @classmethod
    def open_title(cls, override: PathLikeStr | None = None) -> Storage:
        """Open a read-only title storage container."""
        override_str = os.fspath(override) if override is not None else None
        return cls(storage_open_title(override_str))

    @classmethod
    def open_user(cls, org: str, app: str) -> Storage:
        """Open a user read/write storage container."""
        return cls(storage_open_user(org, app))

    @classmethod
    def open_file(cls, path: PathLikeStr) -> Storage:
        """Open a local filesystem storage container rooted at ``path``."""
        return cls(storage_open_file(os.fspath(path)))

    @property
    def ready(self) -> bool:
        return self._raw.ready

    @property
    def space_remaining(self) -> int:
        return self._raw.space_remaining

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def read_file(self, path: str) -> bytes:
        return self._raw.read_file(path)

    def write_file(self, path: str, data: bytes | bytearray | memoryview) -> None:
        self._raw.write_file(path, data)

    def file_size(self, path: str) -> int:
        return self._raw.file_size(path)

    def remove(self, path: str) -> None:
        self._raw.remove(path)

    def mkdir(self, path: str) -> None:
        self._raw.mkdir(path)

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> Storage:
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
            return "<Storage (closed)>"
        return "<Storage (open)>"


__all__: list[str] = [
    "Storage",
]
