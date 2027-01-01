"""Pythonic bindings for SDL3 subprocess management (SDL_process.h)."""

from __future__ import annotations

from typing import TYPE_CHECKING

from . import NativeProcess, process_create

if TYPE_CHECKING:
    from collections.abc import Sequence
    from types import TracebackType


class Process:
    """Handle for a spawned subprocess created via SDL3."""

    def __init__(self, raw: NativeProcess) -> None:
        self._raw = raw

    @classmethod
    def create(cls, args: Sequence[str], *, pipe_stdio: bool = True) -> Process:
        """Spawn a new subprocess with the given argument vector."""
        return cls(process_create(list(args), pipe_stdio=pipe_stdio))

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def wait(self, block: bool = True) -> int | None:
        """Wait for the process to exit and return its exit code (or None if still running)."""
        return self._raw.wait(block=block)

    def read(self) -> bytes:
        """Read all output from the process's piped stdout."""
        return self._raw.read()

    def kill(self, force: bool = False) -> None:
        """Terminate the process (gracefully unless ``force=True``)."""
        self._raw.kill(force=force)

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> Process:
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
            return "<Process (closed)>"
        return "<Process (open)>"


__all__: list[str] = [
    "Process",
]
