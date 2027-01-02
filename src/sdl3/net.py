"""Networking via SDL3_net (``sdl3.net``)."""

try:
    from . import Address, DatagramSocket, Server, Stream, connect, resolve_hostname
    from . import net_compare_addresses as compare_addresses
    from . import net_get_local_addresses as get_local_addresses
    from . import net_get_version as get_version
    from . import net_simulate_resolution_loss as simulate_resolution_loss
    from . import net_wait_any as wait_any
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.net is not available: this build of sdl3-python was configured without "
        "SDL3_net support"
    ) from exc

__all__ = [
    "Address",
    "DatagramSocket",
    "Server",
    "Stream",
    "compare_addresses",
    "connect",
    "get_local_addresses",
    "get_version",
    "resolve_hostname",
    "simulate_resolution_loss",
    "wait_any",
]
