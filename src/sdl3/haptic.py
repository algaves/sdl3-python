"""Pythonic bindings for SDL3 haptic force-feedback devices (SDL_haptic.h)."""

from __future__ import annotations

from typing import TYPE_CHECKING

from . import Haptic as _NativeHaptic
from . import haptic_get_ids

if TYPE_CHECKING:
    from types import TracebackType


class Haptic:
    """Open SDL3 haptic device with Pythonic lifecycle management."""

    def __init__(self, instance_id: int) -> None:
        self._raw = _NativeHaptic(instance_id)

    @property
    def id(self) -> int:
        return self._raw.id

    @property
    def name(self) -> str:
        return self._raw.name

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def rumble_init(self) -> None:
        """Initialize the haptic device for simple rumble playback."""
        self._raw.rumble_init()

    def rumble_play(self, strength: float, length_ms: int) -> None:
        """Play a rumble effect with normalized strength [0.0, 1.0]."""
        self._raw.rumble_play(strength, length_ms)

    def rumble_stop(self) -> None:
        """Stop the currently playing rumble effect."""
        self._raw.rumble_stop()

    def close(self) -> None:
        """Close the haptic device handle."""
        self._raw.close()

    def __enter__(self) -> Haptic:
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
            return "<Haptic (closed)>"
        return f"<Haptic id={self.id} name={self.name!r}>"


def get_ids() -> list[int]:
    """Return the instance IDs of currently connected haptic devices."""
    return list(haptic_get_ids())


__all__: list[str] = [
    "Haptic",
    "get_ids",
]
