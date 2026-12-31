"""Networking via SDL3_net (``sdl3.net``)."""

try:
    from . import Address, DatagramSocket, Server, Stream, connect, resolve_hostname
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.net is not available: this build of sdl3-python was configured without "
        "SDL3_net support"
    ) from exc

__all__ = ["Address", "DatagramSocket", "Server", "Stream", "connect", "resolve_hostname"]
