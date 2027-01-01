"""Pythonic bindings for SDL3 Metal support (SDL_metal.h)."""

from __future__ import annotations

from . import metal_supported


def is_supported() -> bool:
    """Return True if Metal is supported on the current platform."""
    return bool(metal_supported())


__all__: list[str] = [
    "is_supported",
]
