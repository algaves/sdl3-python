"""Pythonic bindings for SDL3 Vulkan support (SDL_vulkan.h)."""

from __future__ import annotations

from . import (
    vk_get_instance_extensions,
    vk_get_proc_addr,
    vk_load_library,
    vk_unload_library,
)


def load_library(path: str | None = None) -> None:
    """Dynamically load the Vulkan loader library."""
    vk_load_library(path)


def unload_library() -> None:
    """Unload a Vulkan loader library previously loaded with :func:`load_library`."""
    vk_unload_library()


def get_instance_extensions() -> list[str]:
    """Return the Vulkan instance extensions required for creating a surface."""
    return list(vk_get_instance_extensions())


def get_proc_addr(instance: int, name: str) -> int:
    """Resolve a Vulkan entry point address using SDL's vkGetInstanceProcAddr."""
    return int(vk_get_proc_addr(instance, name))


__all__: list[str] = [
    "get_instance_extensions",
    "get_proc_addr",
    "load_library",
    "unload_library",
]
