"""Audio decoding via SDL_sound (``sdl3.sound``).

This optional module is only present when sdl3-python was built with
``-DPYSDL3_WITH_SOUND=ON``.
"""

import os
from typing import NamedTuple

try:
    from . import SoundSample as Sample
    from . import sound_get_decoders as get_decoders
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.sound is not available: this build of sdl3-python was configured "
        "without SDL_sound support (rebuild with -DPYSDL3_WITH_SOUND=ON)"
    ) from exc


class DecodedAudio(NamedTuple):
    """A fully decoded file: PCM bytes and their audio format."""

    data: bytes
    format: int
    channels: int
    freq: int


def decode_file(path: "str | os.PathLike[str]", ext: "str | None" = None) -> DecodedAudio:
    """Decode the whole audio file at *path* into a :class:`DecodedAudio`."""
    with Sample(os.fspath(path), ext=ext) as sample:
        return DecodedAudio(sample.decode_all(), sample.format, sample.channels, sample.freq)


__all__ = ["DecodedAudio", "Sample", "decode_file", "get_decoders"]
