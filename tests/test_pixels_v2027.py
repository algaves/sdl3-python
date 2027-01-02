"""Tests for pixel formats, palettes and surface conversion (issue #52)."""

# ruff: noqa: PT011 - exception types are the contract

from __future__ import annotations

import gc
import importlib
import os
from typing import TYPE_CHECKING

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3.rect import Color, ColorTuple, FColor

if TYPE_CHECKING:
    from pathlib import Path

RGBA32 = sdl3.PIXELFORMAT_RGBA32
INDEX8 = sdl3.PIXELFORMAT_INDEX8
RED = (255, 0, 0, 255)
GREEN = (0, 255, 0, 255)


def indexed(palette: sdl3.Palette | None, index: int = 1) -> sdl3.Surface:
    surface = sdl3.Surface(2, 2, INDEX8)
    surface.palette = palette
    surface.update(memoryview(bytes([index] * 4)).cast("B", (2, 2)))
    return surface


def two_colors() -> sdl3.Palette:
    palette = sdl3.Palette(2)
    palette.set_colors([RED, GREEN])
    return palette


def first_pixel(surface: sdl3.Surface) -> tuple[int, ...]:
    return tuple(memoryview(surface).tobytes()[:4])


# ---- Format details -------------------------------------------------------


def test_details() -> None:
    fmt = sdl3.get_pixel_format_details(sdl3.PIXELFORMAT_ARGB8888)
    assert fmt.format == sdl3.PIXELFORMAT_ARGB8888
    assert fmt.name == sdl3.get_pixel_format_name(fmt.format) == "SDL_PIXELFORMAT_ARGB8888"
    assert (fmt.bits_per_pixel, fmt.bytes_per_pixel) == (32, 4)
    assert fmt.masks == (0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    assert fmt.bits == (8, 8, 8, 8)
    assert fmt.shifts == (16, 8, 0, 24)
    assert "ARGB8888" in repr(fmt)
    with pytest.raises(AttributeError):
        fmt.name = "x"  # type: ignore[misc]
    with pytest.raises(TypeError):
        sdl3.PixelFormatDetails()


def test_details_errors() -> None:
    for bad in (sdl3.PIXELFORMAT_UNKNOWN, 12345, 0x1FFFFFFF):
        with pytest.raises(ValueError):
            sdl3.get_pixel_format_details(bad)
    assert sdl3.get_pixel_format_name(12345) == "SDL_PIXELFORMAT_UNKNOWN"


def test_map_and_get() -> None:
    fmt = sdl3.get_pixel_format_details(sdl3.PIXELFORMAT_ARGB8888)
    pixel = fmt.map_rgba(255, 128, 0, 255)
    assert pixel == 0xFFFF8000
    assert fmt.map_rgba(255, 128, 0) == pixel
    assert fmt.map_rgba(r=255, g=128, b=0) == pixel
    assert fmt.map_rgba((255, 128, 0)) == pixel
    assert fmt.map_rgba({"r": 255, "g": 128, "b": 0}) == pixel
    assert fmt.map_rgba(Color(255, 128, 0)) == pixel
    assert fmt.map_rgba(FColor(1.0, 128 / 255, 0.0)) == pixel
    color = fmt.get_rgba(pixel)
    assert isinstance(color, ColorTuple)
    assert color == (255, 128, 0, 255)
    assert fmt.get_rgba(pixel=0) == (0, 0, 0, 0)
    assert sdl3.get_pixel_format_details(sdl3.PIXELFORMAT_ARGB2101010).get_rgba(0xFFFFFFFF) == (
        255,
        255,
        255,
        255,
    )


def test_map_and_get_errors() -> None:
    fmt = sdl3.get_pixel_format_details(RGBA32)
    for args in ((), (1, 2), (1, 2, 3, 4, 5)):
        with pytest.raises((TypeError, ValueError)):
            fmt.map_rgba(*args)  # type: ignore[call-overload]
    with pytest.raises(ValueError):
        fmt.map_rgba(256, 0, 0)
    with pytest.raises(TypeError):
        fmt.map_rgba(0, 0, 0, palette=1)  # type: ignore[call-overload]
    for bad in (-1, 2**32):
        with pytest.raises(OverflowError):
            fmt.get_rgba(bad)
    for no_channels in (sdl3.PIXELFORMAT_RGBA128_FLOAT, 0x32595559):  # float, YUY2
        other = sdl3.get_pixel_format_details(no_channels)
        with pytest.raises(ValueError, match="no packed color channels"):
            other.map_rgba(1, 2, 3)
        with pytest.raises(ValueError):
            other.get_rgba(0)


def test_map_indexed() -> None:
    fmt = sdl3.get_pixel_format_details(INDEX8)
    with pytest.raises(ValueError, match="palette is required"):
        fmt.map_rgba(0, 0, 0)
    with pytest.raises(ValueError, match="palette is required"):
        fmt.get_rgba(0)
    palette = two_colors()
    assert fmt.map_rgba(10, 250, 0, palette=palette) == 1
    assert fmt.map_rgba((250, 0, 0), palette=palette) == 0
    assert fmt.get_rgba(1, palette) == GREEN
    assert fmt.get_rgba(0, palette=palette) == RED
    with pytest.raises(ValueError, match="not an index"):
        fmt.get_rgba(2, palette)
    index4 = sdl3.get_pixel_format_details(sdl3.PIXELFORMAT_INDEX4LSB)
    with pytest.raises(ValueError, match="more colors"):
        index4.map_rgba(0, 0, 0, palette=sdl3.Palette(256))
    palette.close()
    with pytest.raises(ValueError, match="closed"):
        fmt.get_rgba(0, palette)


# ---- Palette --------------------------------------------------------------


def test_palette_sequence() -> None:
    with sdl3.Palette(3) as palette:
        assert len(palette) == 3
        assert list(palette) == [(255, 255, 255, 255)] * 3
        palette[0] = (0, 0, 0)
        palette[-1] = Color(1, 2, 3, 4)
        assert isinstance(palette[0], ColorTuple)
        assert list(palette) == [(0, 0, 0, 255), (255, 255, 255, 255), (1, 2, 3, 4)]
        palette.set_colors(iter([RED, GREEN]), first=1)
        assert list(palette) == [(0, 0, 0, 255), RED, GREEN]
        palette.set_colors([], first=3)
        assert "3" in repr(palette)
    assert repr(palette) == "<Palette closed>"
    palette.close()


def test_palette_errors() -> None:
    for bad in (0, -1, 257):
        with pytest.raises(ValueError):
            sdl3.Palette(bad)
    palette = sdl3.Palette(2)
    for index in (2, -3):
        with pytest.raises(IndexError):
            palette[index]
        with pytest.raises(IndexError):
            palette[index] = RED
    with pytest.raises(TypeError):
        del palette[0]  # type: ignore[attr-defined]
    with pytest.raises(ValueError):
        palette[0] = (0, 0, 300)
    for colors, first in (([RED] * 3, 0), ([RED], 2), ([RED], -1), ([RED] * 300, 0), ([], 3)):
        with pytest.raises(ValueError):
            palette.set_colors(colors, first)
    with pytest.raises(ValueError):
        palette.set_colors([RED, (1,)])
    assert palette[0] == (255, 255, 255, 255)  # nothing was written
    palette.close()
    for use in (
        lambda: len(palette),
        lambda: palette[0],
        lambda: palette[-1],
        lambda: palette.set_colors([RED]),
        palette.__enter__,
    ):
        with pytest.raises(ValueError, match="closed"):
            use()
    with pytest.raises(ValueError, match="closed"):
        palette[0] = RED


# ---- Surface.palette ------------------------------------------------------


def test_surface_palette() -> None:
    surface = sdl3.Surface(2, 2, INDEX8)
    assert surface.palette is None
    palette = two_colors()
    surface.palette = palette
    palette.close()  # the surface keeps its own reference
    handle = surface.palette
    assert handle is not None
    assert list(handle) == [RED, GREEN]
    handle[0] = GREEN
    again = surface.palette
    assert again is not None
    assert again[0] == GREEN
    surface.palette = again  # setting the current palette is harmless
    surface.close()
    assert list(handle) == [GREEN, GREEN]  # outlives the surface


def test_surface_palette_none_and_errors() -> None:
    surface = indexed(two_colors())
    surface.palette = None
    assert surface.palette is None
    with pytest.raises(TypeError):
        surface.palette = 3  # type: ignore[assignment]
    with pytest.raises(TypeError):
        del surface.palette
    closed = two_colors()
    closed.close()
    with pytest.raises(ValueError, match="closed"):
        surface.palette = closed
    with pytest.raises(sdl3.SdlError):
        sdl3.Surface(2, 2, RGBA32).palette = two_colors()
    with pytest.raises(sdl3.SdlError):
        sdl3.Surface(2, 2, sdl3.PIXELFORMAT_INDEX4LSB).palette = sdl3.Palette(256)
    assert sdl3.Surface(2, 2, RGBA32).palette is None


def test_closed_surface_with_views() -> None:
    surface = indexed(two_colors())
    view = memoryview(surface)
    surface.close()
    for use in (
        lambda: surface.palette,
        lambda: surface.convert(RGBA32),
    ):
        with pytest.raises(ValueError, match="closed"):
            use()
    with pytest.raises(ValueError, match="closed"):
        surface.palette = None
    assert view.tobytes() == bytes([1] * 4)
    view.release()


# ---- convert --------------------------------------------------------------


def test_convert_is_independent() -> None:
    source = sdl3.Surface.from_buffer(bytes(RED) * 6, 3, 2, RGBA32)
    result = source.convert(sdl3.PIXELFORMAT_BGRA32)
    assert (result.width, result.height, result.format) == (3, 2, sdl3.PIXELFORMAT_BGRA32)
    assert first_pixel(result) == (0, 0, 255, 255)
    same = source.convert(format=RGBA32)
    memoryview(same)[0, 0, 0] = 9
    assert first_pixel(source) == RED
    source.close()
    assert first_pixel(result) == (0, 0, 255, 255)
    assert first_pixel(same)[0] == 9


def test_convert_with_live_view() -> None:
    source = sdl3.Surface.from_buffer(bytes(RED) * 4, 2, 2, RGBA32)
    view = memoryview(source)
    result = source.convert(sdl3.PIXELFORMAT_RGB24)
    view[0, 0, 0] = 1
    assert memoryview(result).tobytes() == bytes(RED[:3]) * 4
    assert view[0, 0, 0] == 1
    view.release()


def test_convert_indexed() -> None:
    palette = two_colors()
    source = indexed(palette)
    assert first_pixel(source.convert(RGBA32)) == GREEN
    palette[1] = (0, 0, 255)  # shared with the surface
    assert first_pixel(source.convert(RGBA32)) == (0, 0, 255, 255)
    result = sdl3.Surface.from_buffer(bytes(RED) * 4, 2, 2, RGBA32).convert(INDEX8)
    new_palette = result.palette
    assert new_palette is not None
    assert len(new_palette) == 256
    assert first_pixel(result.convert(RGBA32)) == RED
    # Values beyond a short palette must not read past it.
    indexed(two_colors(), index=200).convert(RGBA32)


@pytest.mark.parametrize("name", ["ARGB2101010", "RGBA128_FLOAT"])
def test_convert_index_out_of_palette(name: str) -> None:
    # SDL read past the end of the palette for formats with more than 8 bits per channel.
    wide = getattr(sdl3, f"PIXELFORMAT_{name}")
    surface = sdl3.Surface(256, 1, sdl3.PIXELFORMAT_INDEX8)
    surface.update(memoryview(bytes(range(256))).cast("B", (1, 256)))
    surface.palette = two_colors()
    expected = surface.convert(sdl3.PIXELFORMAT_RGBA32).convert(wide)
    assert bytes(memoryview(surface.convert(wide))) == bytes(memoryview(expected))


def test_convert_errors() -> None:
    surface = sdl3.Surface(2, 2)
    with pytest.raises(sdl3.SdlError):
        surface.convert(sdl3.PIXELFORMAT_UNKNOWN)
    with pytest.raises(sdl3.SdlError):
        surface.convert(12345)
    for low in (sdl3.PIXELFORMAT_INDEX1MSB, sdl3.PIXELFORMAT_INDEX4LSB):
        with pytest.raises(ValueError, match="below 8 bits"):
            surface.convert(low)
    with pytest.raises(TypeError):
        surface.convert()  # type: ignore[call-arg]
    with pytest.raises(sdl3.SdlError):
        indexed(None).convert(RGBA32)
    surface.close()
    with pytest.raises(ValueError, match="closed"):
        surface.convert(RGBA32)


def test_convert_empty() -> None:
    result = sdl3.Surface(0, 0).convert(sdl3.PIXELFORMAT_BGRA32)
    assert (result.width, result.height) == (0, 0)


# Four colors, the last one transparent: SDL_image makes it the color key.
XPM = """/* XPM */
static char *keyed[] = {
"2 2 4 1",
"a c #000000",
"b c #ff0000",
"c c #00ff00",
"d c None",
"ab",
"cd"};
"""


def test_palette_shorter_than_color_key(tmp_path: Path) -> None:
    try:
        image = importlib.import_module("sdl3.image")
    except ImportError:
        pytest.skip("built without sdl3.image")
    path = tmp_path / "keyed.xpm"
    path.write_text(XPM)
    surface = image.load(str(path))
    assert surface.format == INDEX8
    with pytest.raises(ValueError, match="color key"):
        surface.palette = sdl3.Palette(2)
    surface.palette = sdl3.Palette(4)
    surface.convert(RGBA32)


# ---- quit -----------------------------------------------------------------


def test_after_quit() -> None:
    fmt = sdl3.get_pixel_format_details(RGBA32)
    palette = two_colors()
    surface = indexed(palette)
    handle = surface.palette
    assert handle is not None
    sdl3.quit()
    for dead in (palette, handle):
        with pytest.raises(ValueError, match="closed"):
            dead[0]
        assert repr(dead) == "<Palette closed>"
    with pytest.raises(ValueError, match="closed"):
        surface.convert(RGBA32)
    with pytest.raises(ValueError, match="closed"):
        surface.palette  # noqa: B018
    assert fmt.get_rgba(fmt.map_rgba(1, 2, 3, 4)) == (1, 2, 3, 4)
    assert sdl3.get_pixel_format_details(RGBA32).masks == fmt.masks
    with sdl3.Palette(2) as fresh, pytest.raises(ValueError, match="closed"):
        sdl3.get_pixel_format_details(INDEX8).get_rgba(0, handle)
    del palette, handle, surface, fresh
    gc.collect()
