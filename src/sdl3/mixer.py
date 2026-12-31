"""Audio mixing via SDL3_mixer (``sdl3.mixer``)."""

try:
    from . import Audio, Mixer, Track
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.mixer is not available: this build of sdl3-python was configured without "
        "SDL3_mixer support"
    ) from exc

__all__ = ["Audio", "Mixer", "Track"]
