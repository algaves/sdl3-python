"""Tests for the sdl3.ttf additions: render modes, metrics, bytes/IOStream loading."""

from __future__ import annotations

import gc
import os
import sys
from pathlib import Path
from typing import TYPE_CHECKING, Any

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3

if TYPE_CHECKING:
    from collections.abc import Iterator

try:
    from sdl3 import ttf
except ImportError:
    pytest.skip("built without SDL3_ttf", allow_module_level=True)

_FONTS = (
    Path(__file__).parents[1] / "examples/assets/fonts/NotoSans-Regular.ttf",
    Path("/usr/share/fonts/google-noto/NotoSans-Regular.ttf"),
    Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"),
    Path("/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"),
    Path("/System/Library/Fonts/Supplemental/Arial.ttf"),
    Path("C:/Windows/Fonts/arial.ttf"),
)
FONT = next((path for path in _FONTS if path.is_file()), None)
pytestmark = pytest.mark.skipif(FONT is None, reason="no TrueType font found")

MODES = ("solid", "shaded", "blended", "lcd")
TEXT = "The quick brown fox jumps over the lazy dog"


@pytest.fixture(autouse=True)
def _quit_after() -> Iterator[None]:
    yield
    sdl3.quit()


@pytest.fixture
def font() -> Iterator[Any]:
    with ttf.Font(FONT, 16) as opened:
        yield opened


def _data() -> bytes:
    assert FONT is not None
    return FONT.read_bytes()


def _pixels(surface: sdl3.Surface) -> bytes:
    return bytes(memoryview(surface))


@pytest.mark.parametrize("mode", MODES)
def test_modes_and_wrapping(font: Any, mode: str) -> None:
    line = font.render_text(TEXT, mode=mode)
    assert (line.width, line.height) == font.measure(TEXT)
    wrapped = font.render_text(TEXT, mode=mode, wrap_length=120)
    assert wrapped.width <= 120
    assert wrapped.height >= line.height + font.line_skip
    newlines = font.render_text("one\ntwo\nthree", mode=mode, wrap_length=0)
    assert newlines.height >= 2 * font.line_skip


def test_mode_formats(font: Any) -> None:
    formats = {mode: font.render_text("Ag", mode=mode).format for mode in MODES}
    assert formats["solid"] == formats["shaded"]
    assert formats["blended"] == formats["lcd"] != formats["solid"]


def test_color_arguments(font: Any) -> None:
    reference = _pixels(font.render_text("Ag", (10, 200, 30)))
    for kwargs in (
        {"color": (10, 200, 30)},
        {"fg": [10, 200, 30]},
        {"fg": {"r": 10, "g": 200, "b": 30}},
        {"fg": sdl3.rect.Color(10, 200, 30)},
    ):
        assert _pixels(font.render_text("Ag", **kwargs)) == reference
    assert _pixels(font.render_text("Ag", color=None)) == _pixels(font.render_text("Ag"))


@pytest.mark.parametrize("mode", ["shaded", "lcd"])
def test_background(font: Any, tmp_path: Path, mode: str) -> None:
    try:
        from sdl3 import image  # noqa: PLC0415
    except ImportError:
        pytest.skip("built without SDL3_image")

    def saved(**kwargs: Any) -> bytes:
        # Includes the palette, where shaded text keeps its colors.
        image.save_png(font.render_text("Ag", mode=mode, **kwargs), str(tmp_path / "t.png"))
        return (tmp_path / "t.png").read_bytes()

    assert saved() == saved(bg=(0, 0, 0))
    assert saved() != saved(bg={"r": 255, "g": 0, "b": 0})


@pytest.mark.parametrize(
    ("kwargs", "error"),
    [
        ({"color": (1, 2, 3), "fg": (1, 2, 3)}, TypeError),
        ({"mode": "fancy"}, ValueError),
        ({"mode": 1}, TypeError),
        ({"bg": (0, 0, 0)}, ValueError),
        ({"mode": "solid", "bg": (0, 0, 0)}, ValueError),
        ({"fg": (1, 2)}, ValueError),
        ({"mode": "shaded", "bg": "red"}, TypeError),
        ({"wrap_length": -1}, ValueError),
        ({"wrap_length": 16385}, ValueError),
        ({"wrap_length": 2**70}, ValueError),
        ({"wrap_length": 1.5}, TypeError),
    ],
)
def test_render_errors(font: Any, kwargs: dict[str, Any], error: type[Exception]) -> None:
    with pytest.raises(error):
        font.render_text("Ag", **kwargs)


def test_options_are_keyword_only(font: Any) -> None:
    with pytest.raises(TypeError):
        font.render_text("Ag", (1, 2, 3), (1, 2, 3))


def test_metrics(font: Any) -> None:
    assert font.ascent > 0 > font.descent
    assert font.height >= font.ascent
    assert font.line_skip > 0
    font.line_skip = 40
    assert font.line_skip == 40
    assert font.render_text("a\nb", wrap_length=0).height >= 40

    height, width = font.height, font.measure("Ag")[0]
    assert font.outline == 0
    font.outline = 2
    assert font.outline == 2
    assert font.height >= height
    assert font.render_text("Ag").width > width
    font.outline = 0

    assert font.kerning is True
    font.kerning = False
    assert font.kerning is False

    for hinting in (
        ttf.TTF_HINTING_LIGHT,
        ttf.TTF_HINTING_MONO,
        ttf.TTF_HINTING_NONE,
        ttf.TTF_HINTING_NORMAL,
    ):
        font.hinting = hinting
        assert font.hinting == hinting
    font.hinting = ttf.TTF_HINTING_LIGHT_SUBPIXEL  # reads back as LIGHT upstream


@pytest.mark.parametrize("name", ["outline", "line_skip", "hinting"])
def test_property_errors(font: Any, name: str) -> None:
    before = getattr(font, name)
    for value, error in ((-1, ValueError), (2**70, ValueError), (1.5, TypeError)):
        with pytest.raises(error):
            setattr(font, name, value)
    with pytest.raises(AttributeError):
        delattr(font, name)
    assert getattr(font, name) == before


@pytest.mark.parametrize("mode", MODES)
def test_line_positions_do_not_overflow(font: Any, mode: str) -> None:
    # 2049 * 2097151 wraps around to a small positive height, which used to crash.
    font.line_skip = 2097151
    with pytest.raises(ValueError, match="line_skip"):
        font.render_text("\n".join(["a"] * 2050), mode=mode, wrap_length=0)
    font.line_skip = 20
    assert font.render_text("\n".join(["a"] * 2050), mode=mode, wrap_length=0).height > 40000


def test_read_only_metrics(font: Any) -> None:
    for name in ("ascent", "descent", "height"):
        with pytest.raises(AttributeError):
            setattr(font, name, 1)


@pytest.mark.parametrize("kind", [bytes, bytearray, memoryview])
def test_from_bytes(kind: type) -> None:
    source = kind(bytearray(_data()))
    with ttf.Font.from_bytes(source, 16) as loaded, ttf.Font(FONT, 16) as reference:
        if isinstance(source, bytearray):
            source[:] = bytes(len(source))
        del source
        gc.collect()
        # Glyphs are read from the data on first use.
        assert _pixels(loaded.render_text("Zyx@&")) == _pixels(reference.render_text("Zyx@&"))
        assert loaded.size == 16


def test_from_bytes_errors() -> None:
    with pytest.raises(ValueError, match="empty"):
        ttf.Font.from_bytes(b"")
    with pytest.raises(sdl3.SdlError):
        ttf.Font.from_bytes(b"not a font" * 100)
    with pytest.raises(TypeError):
        ttf.Font.from_bytes("text")
    with pytest.raises(sdl3.SdlError):
        ttf.Font.from_bytes(_data(), size=-1)


def test_from_io() -> None:
    stream = sdl3.IOStream.from_bytes(b"skip" + _data())
    stream.seek(4)
    with ttf.Font.from_io(stream, size=16) as loaded:
        assert not stream.closed
        stream.close()
        gc.collect()
        assert loaded.render_text("Zyx@&").width > 0
        loaded.size = 30
        assert loaded.render_text("Qwerty").width > 0


def test_from_io_file() -> None:
    with sdl3.IOStream.from_file(str(FONT)) as stream:
        loaded = ttf.Font.from_io(stream)
    assert loaded.size == 24
    assert loaded.render_text("Ag").width > 0


def test_from_io_errors(tmp_path: Path) -> None:
    with pytest.raises(TypeError):
        ttf.Font.from_io(b"bytes")
    stream = sdl3.IOStream.from_bytes(_data())
    stream.seek(0, 2)
    with pytest.raises(ValueError, match="empty"):
        ttf.Font.from_io(stream)
    stream.close()
    with pytest.raises(ValueError, match="closed"):
        ttf.Font.from_io(stream)
    with sdl3.IOStream.from_bytes(b"not a font" * 100) as garbage, pytest.raises(sdl3.SdlError):
        ttf.Font.from_io(garbage)
    out = str(tmp_path / "out")
    with sdl3.IOStream.from_file(out, "wb") as write_only:
        write_only.write(b"x" * 100)
        write_only.seek(0)
        with pytest.raises(sdl3.SdlError):
            ttf.Font.from_io(write_only)


def _open_all() -> list[Any]:
    with sdl3.IOStream.from_bytes(_data()) as stream:
        return [
            ttf.Font(FONT, 16),
            ttf.Font.from_bytes(_data(), 16),
            ttf.Font.from_io(stream, 16),
        ]


def test_close_and_reopen() -> None:
    first, second, third = _open_all()
    # Unlink from the middle, the head and the tail of the open-font list.
    for opened in (second, third, first):
        opened.close()
        opened.close()
        with pytest.raises(ValueError, match="closed"):
            opened.render_text("Ag")
    first.__init__(FONT, 12)
    first.__init__(FONT, 14)
    assert first.size == 14


def test_use_after_quit() -> None:
    fonts = _open_all()
    sdl3.quit()
    for opened in fonts:
        assert repr(opened) == "<Font closed>"
        for name in ("size", "style", "ascent", "outline", "kerning", "hinting", "line_skip"):
            with pytest.raises(ValueError, match="closed"):
                getattr(opened, name)
        with pytest.raises(ValueError, match="closed"):
            opened.outline = 1
        with pytest.raises(ValueError, match="closed"):
            opened.render_text("Ag", mode="lcd", wrap_length=10)
    again = _open_all()
    fonts[0].close()
    del fonts
    gc.collect()
    for opened in again:
        assert opened.render_text("Ag").width > 0


@pytest.mark.skipif(not sys.platform.startswith("linux"), reason="needs /proc")
def test_quit_releases_file_handles() -> None:
    def handles() -> int:
        return sum(
            os.path.realpath(fd) == os.path.realpath(str(FONT))
            for fd in Path("/proc/self/fd").iterdir()
        )

    before = handles()
    fonts = [ttf.Font(FONT, 16) for _ in range(3)]
    assert handles() == before + 3
    sdl3.quit()
    assert handles() == before
    assert len(fonts) == 3


def test_hinting_constants_are_not_in_sdl3() -> None:
    assert not hasattr(sdl3, "TTF_HINTING_LIGHT")
