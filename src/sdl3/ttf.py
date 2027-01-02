"""TrueType font rendering via SDL3_ttf (``sdl3.ttf``)."""

try:
    from . import (
        TTF_HINTING_LIGHT,
        TTF_HINTING_LIGHT_SUBPIXEL,
        TTF_HINTING_MONO,
        TTF_HINTING_NONE,
        TTF_HINTING_NORMAL,
        TTF_STYLE_BOLD,
        TTF_STYLE_ITALIC,
        TTF_STYLE_NORMAL,
        TTF_STYLE_STRIKETHROUGH,
        TTF_STYLE_UNDERLINE,
        Font,
    )
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.ttf is not available: this build of sdl3-python was configured without "
        "SDL3_ttf support"
    ) from exc

__all__ = [
    "TTF_HINTING_LIGHT",
    "TTF_HINTING_LIGHT_SUBPIXEL",
    "TTF_HINTING_MONO",
    "TTF_HINTING_NONE",
    "TTF_HINTING_NORMAL",
    "TTF_STYLE_BOLD",
    "TTF_STYLE_ITALIC",
    "TTF_STYLE_NORMAL",
    "TTF_STYLE_STRIKETHROUGH",
    "TTF_STYLE_UNDERLINE",
    "Font",
]
