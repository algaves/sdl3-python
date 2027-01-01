"""Pythonic bindings for SDL3 OpenGL context and attribute APIs (SDL_video.h)."""

from __future__ import annotations

from enum import IntEnum
from typing import TYPE_CHECKING, Any

from . import (
    GL_ALPHA_SIZE,
    GL_BLUE_SIZE,
    GL_CONTEXT_MAJOR_VERSION,
    GL_CONTEXT_MINOR_VERSION,
    GL_CONTEXT_PROFILE_MASK,
    GL_DEPTH_SIZE,
    GL_DOUBLEBUFFER,
    GL_GREEN_SIZE,
    GL_RED_SIZE,
    GL_STENCIL_SIZE,
    gl_extension_supported,
    gl_get_attribute,
    gl_get_proc_address,
    gl_get_swap_interval,
    gl_reset_attributes,
    gl_set_attribute,
    gl_set_swap_interval,
)
from . import NativeGLContext as _NativeGLContext

if TYPE_CHECKING:
    from types import TracebackType


class GLAttr(IntEnum):
    """OpenGL window creation attributes."""

    RED_SIZE = GL_RED_SIZE
    GREEN_SIZE = GL_GREEN_SIZE
    BLUE_SIZE = GL_BLUE_SIZE
    ALPHA_SIZE = GL_ALPHA_SIZE
    DEPTH_SIZE = GL_DEPTH_SIZE
    STENCIL_SIZE = GL_STENCIL_SIZE
    DOUBLEBUFFER = GL_DOUBLEBUFFER
    CONTEXT_MAJOR_VERSION = GL_CONTEXT_MAJOR_VERSION
    CONTEXT_MINOR_VERSION = GL_CONTEXT_MINOR_VERSION
    CONTEXT_PROFILE_MASK = GL_CONTEXT_PROFILE_MASK


def set_attribute(attr: GLAttr | int, value: int) -> None:
    """Set an OpenGL window creation attribute."""
    gl_set_attribute(int(attr), int(value))


def get_attribute(attr: GLAttr | int) -> int:
    """Get the actual value for an OpenGL attribute."""
    return int(gl_get_attribute(int(attr)))


def get_proc_address(name: str) -> int:
    """Get an OpenGL function pointer address by name."""
    return int(gl_get_proc_address(name))


def extension_supported(ext: str) -> bool:
    """Return True if the given OpenGL extension is supported."""
    return bool(gl_extension_supported(ext))


def get_swap_interval() -> int:
    """Get the swap interval for the current OpenGL context."""
    return int(gl_get_swap_interval())


def set_swap_interval(interval: int) -> None:
    """Set the swap interval for the current OpenGL context."""
    gl_set_swap_interval(int(interval))


def reset_attributes() -> None:
    """Reset all OpenGL attributes to their default values."""
    gl_reset_attributes()


class GLContext:
    """OpenGL context wrapper with context manager support."""

    def __init__(self, window: Any) -> None:
        self._raw = _NativeGLContext(window)

    @property
    def is_closed(self) -> bool:
        return self._raw.is_closed

    def make_current(self, window: Any) -> None:
        self._raw.make_current(window)

    def swap(self, window: Any) -> None:
        self._raw.swap(window)

    def close(self) -> None:
        self._raw.close()

    def __enter__(self) -> GLContext:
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
            return "<GLContext (closed)>"
        return "<GLContext (open)>"


__all__: list[str] = [
    "GLAttr",
    "GLContext",
    "extension_supported",
    "get_attribute",
    "get_proc_address",
    "get_swap_interval",
    "reset_attributes",
    "set_attribute",
    "set_swap_interval",
]
