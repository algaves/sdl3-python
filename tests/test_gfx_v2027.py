"""Tests for the optional sdl3.gfx module (issue #55)."""

# ruff: noqa: PT011, TC003 - exception types are the contract; runtime annotations

from __future__ import annotations

import math
import os
import struct
import threading
import time
from collections.abc import Iterator
from pathlib import Path
from typing import TYPE_CHECKING, Any, Callable

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3 import blendmode, system
from sdl3.rect import Color, FColor, FPoint, FRect, Point, Rect
from sdl3.timer import Clock

if TYPE_CHECKING:
    from sdl3 import gfx
else:
    try:
        from sdl3 import gfx
    except ImportError as exc:
        gfx = None
        IMPORT_ERROR = str(exc)

needs_gfx = pytest.mark.skipif(gfx is None, reason="built without PYSDL3_WITH_GFX")

SIZE = 64
WHITE = (255, 255, 255)
RGBA32 = sdl3.Surface(1, 1).format
Pixels = dict[tuple[int, int], tuple[int, int, int]] if TYPE_CHECKING else dict


@pytest.mark.skipif(gfx is not None, reason="built with PYSDL3_WITH_GFX")
def test_missing_module_raises_clear_import_error() -> None:
    assert "PYSDL3_WITH_GFX=ON" in IMPORT_ERROR
    with pytest.raises(ImportError, match="PYSDL3_WITH_GFX=ON"):
        _ = sdl3.gfx
    assert not [name for name in dir(sdl3) if "gfx" in name]


@pytest.fixture
def renderer() -> Iterator[sdl3.Renderer]:
    try:
        sdl3.init(sdl3.INIT_VIDEO)
    except sdl3.SdlError as exc:
        pytest.skip(f"video unavailable: {exc}")
    with sdl3.Window("gfx-v2027", SIZE, SIZE) as win, sdl3.Renderer(win, "software") as ren:
        yield ren
    sdl3.quit()


@pytest.fixture
def draw(
    renderer: sdl3.Renderer, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> Iterator[Callable[..., Pixels]]:
    """Call a gfx function on a black frame and return the pixels it lit.

    The dummy video driver can save each presented frame as a BMP file.
    """
    if os.environ["SDL_VIDEODRIVER"] != "dummy":
        pytest.skip("needs the dummy video driver")
    monkeypatch.chdir(tmp_path)
    system.set_hint("SDL_VIDEO_DUMMY_SAVE_FRAMES", "1")

    def run(function: Callable[..., None], *args: Any, **kwargs: Any) -> Pixels:
        renderer.clear(0, 0, 0)
        function(renderer, *args, **kwargs)
        renderer.present()
        (path,) = tmp_path.glob("*.bmp")
        data = path.read_bytes()
        path.unlink()
        offset, width, height, bits = struct.unpack_from("<10xI4xii2xH", data)
        step, pitch = bits // 8, (width * bits // 8 + 3) & ~3
        assert (width, abs(height)) == (SIZE, SIZE)
        lit = {}
        for y in range(SIZE):
            row = offset + pitch * (SIZE - 1 - y if height > 0 else y)
            for x in range(SIZE):
                b, g, r = data[row + x * step : row + x * step + 3]
                if r or g or b:
                    lit[x, y] = (r, g, b)
        return lit

    yield run
    system.set_hint("SDL_VIDEO_DUMMY_SAVE_FRAMES", "0")


def box(pixels: Pixels) -> tuple[int, int, int, int]:
    """(left, top, right, bottom), inclusive."""
    xs, ys = [x for x, _ in pixels], [y for _, y in pixels]
    return min(xs), min(ys), max(xs), max(ys)


@needs_gfx
def test_circle(draw: Callable[..., Pixels]) -> None:
    for kwargs in ({}, {"aa": True}):
        lit = draw(gfx.circle, 32, 30, 20, (255, 200, 0, 255), **kwargs)
        strong = [p for p, c in lit.items() if c[0] > 100]
        assert all(abs(math.hypot(x - 32, y - 30) - 20) < 1.5 for x, y in strong)
        for point in ((12, 30), (52, 30), (32, 10), (32, 50)):
            assert lit[point][0] > 200
        assert (32, 30) not in lit
    assert len({c[0] for c in lit.values()}) > 10  # shades of the antialiased one


@needs_gfx
def test_filled_circle_and_ellipses(draw: Callable[..., Pixels]) -> None:
    lit = draw(gfx.filled_circle, 32, 32, 10, (255, 100, 0))
    assert set(lit.values()) == {(255, 100, 0)}
    for x in range(SIZE):
        for y in range(SIZE):
            distance = math.hypot(x - 32, y - 32)
            if abs(distance - 10) > 1:
                assert ((x, y) in lit) == (distance < 10)
    assert box(draw(gfx.ellipse, 32, 32, 20, 8, WHITE)) == (12, 24, 52, 40)
    assert box(draw(gfx.filled_ellipse, 32, 32, 8, 20, WHITE)) == (24, 12, 40, 52)
    aa = draw(gfx.ellipse, 32, 32, 20, 8, WHITE, aa=True)
    assert {(12, 32), (52, 32), (32, 24), (32, 40)} <= set(aa)


@needs_gfx
@pytest.mark.parametrize("aa", [False, True])
def test_degenerate_radii(draw: Callable[..., Pixels], aa: bool) -> None:
    assert set(draw(gfx.circle, 5, 6, 0, WHITE, aa=aa)) == {(5, 6)}
    assert box(draw(gfx.ellipse, 32, 32, 0, 5, WHITE, aa=aa)) == (32, 27, 32, 37)
    assert draw(gfx.circle, 32, 32, 0.25, WHITE, aa=aa)
    assert draw(gfx.ellipse, 32, 32, 0.25, 9, WHITE, aa=aa)


@needs_gfx
def test_largest_radius_is_accurate(draw: Callable[..., Pixels]) -> None:
    """One more than about 1020 overflows upstream and draws stray pixels."""
    for aa in (False, True):
        for x, y in ((32 - 1000, 32), (32, 32 + 1000), (32 + 707, 32 - 707)):
            lit = draw(gfx.circle, x, y, 1000, WHITE, aa=aa)
            assert lit
            assert all(abs(math.hypot(px - x, py - y) - 1000) < 2.5 for px, py in lit)
    assert len(draw(gfx.filled_circle, 32, 32, 1000, WHITE)) == SIZE * SIZE


def angles(pixels: Pixels, x: int, y: int) -> set[int]:
    return {round(math.degrees(math.atan2(py - y, px - x))) % 360 for px, py in pixels}


@needs_gfx
def test_arc(draw: Callable[..., Pixels]) -> None:
    quarter = angles(draw(gfx.arc, 32, 32, 20, 0, 90, WHITE), 32, 32)
    # SDL3_gfx may leave out the pixels at the ends.
    assert min(quarter) in range(4)
    assert max(quarter) in range(87, 91)
    through_zero = draw(gfx.arc, 32, 32, 20, 300, 60, WHITE)
    assert through_zero == draw(gfx.arc, 32, 32, 20, -60, 60, WHITE)
    assert through_zero == draw(gfx.arc, 32, 32, 20, 300, 420, WHITE)
    assert all(x > 32 for x, _ in through_zero)
    circle = draw(gfx.circle, 32, 32, 20, WHITE)
    assert draw(gfx.arc, 32, 32, 20, 0, 360, WHITE) == circle
    assert draw(gfx.arc, 32, 32, 20, -350, 2**31 - 1, WHITE) == circle


@needs_gfx
def test_pie(draw: Callable[..., Pixels]) -> None:
    outline = draw(gfx.pie, 10, 10, 40, 0, 90, WHITE)
    filled = draw(gfx.pie, 10, 10, 40, 0, 90, WHITE, filled=True)
    assert box(outline) == (10, 10, 50, 50)
    assert (20, 20) not in outline
    assert (20, 20) in filled
    assert abs(len(filled) - math.pi * 40**2 / 4) < 100
    assert draw(gfx.pie, 32, 32, 9, 0, 360, WHITE) == draw(gfx.circle, 32, 32, 9, WHITE)
    whole = draw(gfx.pie, 32, 32, 9, 90, 450, WHITE, filled=True)
    assert whole == draw(gfx.filled_circle, 32, 32, 9, WHITE)


@needs_gfx
def test_rounded_rect(draw: Callable[..., Pixels]) -> None:
    for filled in (False, True):
        for radius in (0, 1, 1.5, 8, 15, 1000, 1e30):
            lit = draw(gfx.rounded_rect, (10, 12, 40, 30), radius, WHITE, filled=filled)
            assert box(lit) == (10, 12, 49, 41), (filled, radius)
            assert ((10, 12) in lit) == (radius <= 1.5)
            assert ((30, 27) in lit) == filled
        for size in ((1, 1), (1, 9), (9, 1), (2, 2), (3, 9), (5, 5)):
            lit = draw(gfx.rounded_rect, (3, 4, *size), 50, WHITE, filled=filled)
            assert box(lit) == (3, 4, 2 + size[0], 3 + size[1]), (filled, size)
        assert not draw(gfx.rounded_rect, (3, 4, 0, 9), 5, WHITE, filled=filled)
    assert len(draw(gfx.rounded_rect, (10, 12, 40, 30), 0, WHITE, filled=True)) == 1200


@needs_gfx
def test_polygon(draw: Callable[..., Pixels]) -> None:
    square = [(10, 10), (30, 10), (30, 30), (10, 30)]
    assert len(draw(gfx.polygon, square, WHITE)) == 80
    assert len(draw(gfx.polygon, square, WHITE, aa=True)) == 80
    assert len(draw(gfx.polygon, square, WHITE, filled=True)) >= 400
    # Pentagram: an odd number of corners and self-intersection.
    star = [(32 + 25 * math.sin(a * 4 * math.pi / 5), 32 - 25 * math.cos(a * 4 * math.pi / 5))
            for a in range(5)]  # fmt: skip
    lit = draw(gfx.polygon, iter(star), WHITE, filled=True)
    assert (32, 32) not in lit  # even-odd rule
    assert (32, 15) in lit
    many = [(32 + 20 * math.cos(a / 50), 32 + 20 * math.sin(a / 50)) for a in range(315)]
    assert abs(len(draw(gfx.polygon, many, WHITE, filled=True)) - 1257) < 120


@needs_gfx
def test_lines(draw: Callable[..., Pixels]) -> None:
    assert box(draw(gfx.aa_line, (5, 5), (50, 20), WHITE)) == (5, 5, 50, 20)
    assert len(draw(gfx.thick_line, (10, 32), (50, 32), 10, WHITE)) in range(360, 460)
    diagonal = draw(gfx.thick_line, (10, 10), (50, 50), width=4, color=WHITE)
    assert all(abs(x - y) <= 4 for x, y in diagonal)
    for width, left in ((1, 20), (4, 18), (9, 16)):
        dot = draw(gfx.thick_line, (20, 20), (20, 20), width, WHITE)
        assert box(dot) == (left, left, left + width - 1, left + width - 1)
    assert set(draw(gfx.thick_line, (3, 7), (9, 7), 1, WHITE)) == {(x, 7) for x in range(3, 10)}


@needs_gfx
def test_bezier(draw: Callable[..., Pixels]) -> None:
    lit = draw(gfx.bezier, [(0, 50), (32, 0), (60, 50)], steps=20, color=WHITE)
    assert {(0, 50), (60, 50)} <= set(lit)
    assert min(y for _, y in lit) in range(23, 28)
    # Every control point count must end at the last point, not jump to (0, 0).
    for count in range(3, 21):
        points = [(20 + 2 * i, 40 + i % 2) for i in range(count)]
        for steps in (2, 7, 1000):
            left, top, right, _ = box(draw(gfx.bezier, points, steps, WHITE))
            assert (left, right) == (20, 20 + 2 * (count - 1))
            assert top >= 39


@needs_gfx
def test_geometry_and_color_types(draw: Callable[..., Pixels]) -> None:
    expected = draw(gfx.thick_line, (5, 5), (40, 30), 3, (255, 0, 51, 255))
    for color in (Color(255, 0, 51), FColor(1.0, 0.0, 0.2), {"r": 255, "g": 0, "b": 51}):
        assert draw(gfx.thick_line, FPoint(5, 5), {"x": 40, "y": 30}, 3, color) == expected
    square = draw(gfx.rounded_rect, (5, 5, 20, 20), 4, WHITE)
    for rect in (Rect(5, 5, 20, 20), FRect(5, 5, 20, 20), {"x": 5, "y": 5, "w": 20, "h": 20}):
        assert draw(gfx.rounded_rect, rect, 4, WHITE) == square
    triangle = [Point(1, 1), Point(9, 1), Point(5, 9)]
    assert draw(gfx.polygon, triangle, WHITE) == draw(gfx.polygon, [(1, 1), (9, 1), (5, 9)], WHITE)
    half = draw(gfx.filled_circle, 32, 32, 5, (255, 255, 255, 128))
    assert 120 < half[32, 32][0] < 136


SHAPES: list[tuple[str, tuple[Any, ...]]] = [
    ("aa_line", ((1, 2), (30, 9), WHITE)),
    ("thick_line", ((1, 2), (30, 9), 4, WHITE)),
    ("circle", (9, 9, 5, WHITE)),
    ("filled_circle", (9, 9, 5, WHITE)),
    ("ellipse", (9, 9, 5, 7, WHITE)),
    ("filled_ellipse", (9, 9, 5, 7, WHITE)),
    ("arc", (9, 9, 5, 0, 90, WHITE)),
    ("pie", (9, 9, 5, 0, 90, WHITE)),
    ("rounded_rect", ((1, 1, 20, 20), 5, WHITE)),
    ("polygon", ([(1, 1), (9, 1), (5, 9)], WHITE)),
    ("bezier", ([(1, 1), (9, 1), (5, 9)], 5, WHITE)),
]


@needs_gfx
@pytest.mark.parametrize(("name", "args"), SHAPES)
def test_renderer_state_and_errors(
    renderer: sdl3.Renderer, name: str, args: tuple[Any, ...]
) -> None:
    function = getattr(gfx, name)
    renderer.draw_color = (1, 2, 3, 4)
    renderer.blend_mode = blendmode.BLENDMODE_ADD
    assert function(renderer, *args) is None
    assert renderer.draw_color == (1, 2, 3, 4)
    assert renderer.blend_mode == blendmode.BLENDMODE_ADD
    with pytest.raises(TypeError):
        function(None, *args)
    with pytest.raises(TypeError):
        function(renderer, *args[:-1], 5)
    with pytest.raises(ValueError):
        function(renderer, *args[:-1], (256, 0, 0))
    renderer.close()
    with pytest.raises(ValueError, match="destroyed"):
        function(renderer, *args)


@needs_gfx
def test_draw_after_quit() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    ren = sdl3.Renderer(sdl3.Window("gfx", 8, 8), "software")
    sdl3.quit()
    with pytest.raises(ValueError, match="destroyed"):
        gfx.circle(ren, 1, 1, 1, WHITE)


@needs_gfx
@pytest.mark.parametrize("bad", [16001, -16001, 32768, 1e30, math.inf, -math.inf, math.nan])
def test_out_of_range_values_are_rejected(renderer: sdl3.Renderer, bad: float) -> None:
    calls: list[tuple[Callable[..., None], tuple[Any, ...]]] = [
        (gfx.aa_line, ((bad, 0), (1, 1), WHITE)),
        (gfx.aa_line, ((0, 0), (1, bad), WHITE)),
        (gfx.thick_line, ((0, bad), (1, 1), 2, WHITE)),
        (gfx.thick_line, ((0, 0), (1, 1), bad, WHITE)),
        (gfx.circle, (bad, 0, 1, WHITE)),
        (gfx.circle, (0, bad, 1, WHITE)),
        (gfx.circle, (0, 0, bad, WHITE)),
        (gfx.filled_circle, (0, 0, bad, WHITE)),
        (gfx.ellipse, (0, 0, bad, 1, WHITE)),
        (gfx.filled_ellipse, (0, 0, 1, bad, WHITE)),
        (gfx.arc, (0, 0, bad, 0, 90, WHITE)),
        (gfx.pie, (0, 0, bad, 0, 90, WHITE)),
        (gfx.rounded_rect, ((bad, 0, 1, 1), 1, WHITE)),
        (gfx.rounded_rect, ((0, 0, bad, 1), 1, WHITE)),
        (gfx.polygon, ([(0, 0), (1, 1), (bad, 0)], WHITE)),
        (gfx.bezier, ([(0, 0), (1, 1), (bad, 0)], 5, WHITE)),
    ]
    for function, args in calls:
        with pytest.raises(ValueError):
            function(renderer, *args)
    with pytest.raises((OverflowError, ValueError, TypeError)):
        gfx.arc(renderer, 0, 0, 1, 0, 2**31, WHITE)


@needs_gfx
def test_invalid_arguments(renderer: sdl3.Renderer) -> None:
    two, many = [(0, 0), (1, 1)], [(i, 0) for i in range(21)]
    for call in (
        lambda: gfx.circle(renderer, 0, 0, 1001, WHITE),
        lambda: gfx.circle(renderer, 0, 0, -1, WHITE),
        lambda: gfx.thick_line(renderer, (0, 0), (1, 1), 0.5, WHITE),
        lambda: gfx.thick_line(renderer, (0, 0), (1, 1), 1001, WHITE),
        lambda: gfx.rounded_rect(renderer, (0, 0, -1, 5), 1, WHITE),
        lambda: gfx.rounded_rect(renderer, (0, 0, 5, 5), -1, WHITE),
        lambda: gfx.rounded_rect(renderer, (0, 0, 5, 5), math.inf, WHITE),
        lambda: gfx.polygon(renderer, two, WHITE),
        lambda: gfx.polygon(renderer, [(0, 0)] * 65536, WHITE),
        lambda: gfx.polygon(renderer, [*two, (2, 0)], WHITE, filled=True, aa=True),
        lambda: gfx.bezier(renderer, two, 5, WHITE),
        lambda: gfx.bezier(renderer, many, 5, WHITE),
        lambda: gfx.bezier(renderer, many[:3], 1, WHITE),
        lambda: gfx.bezier(renderer, many[:3], 1001, WHITE),
    ):
        with pytest.raises(ValueError):
            call()
    with pytest.raises(TypeError):
        gfx.polygon(renderer, 5, WHITE)  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        gfx.circle(renderer, 0, 0, 1, WHITE, True)  # type: ignore[misc]


@needs_gfx
def test_extreme_coordinates(renderer: sdl3.Renderer) -> None:
    edge = [(-16000, -16000), (16000, -16000), (16000, 16000), (-16000, 16000)]
    gfx.polygon(renderer, edge, WHITE, filled=True)
    gfx.polygon(renderer, edge, WHITE, aa=True)
    gfx.thick_line(renderer, edge[0], edge[2], 1000, WHITE)
    gfx.pie(renderer, 16000, -16000, 1000, 0, 359, WHITE, filled=True)
    gfx.rounded_rect(renderer, (-16000, -16000, 32000, 32000), 16000, WHITE)
    gfx.rounded_rect(renderer, (-16000, -16000, 32000, 32000), 16000, WHITE, filled=True)


def rgba(rows: list[list[tuple[int, int, int, int]]]) -> sdl3.Surface:
    data = b"".join(bytes(p) for row in rows for p in row)
    return sdl3.Surface.from_buffer(data, len(rows[0]), len(rows), RGBA32)


def rows_of(surface: sdl3.Surface) -> list[list[tuple[int, ...]]]:
    width, data = surface.width, memoryview(surface).tobytes()
    pixels = [tuple(data[i : i + 4]) for i in range(0, len(data), 4)]
    return [pixels[i : i + width] for i in range(0, len(pixels), width)]


R, G, B, W = (255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)


@needs_gfx
def test_rotozoom_turns_counterclockwise() -> None:
    quadrants = rgba([[R] * 4 + [G] * 4] * 4 + [[B] * 4 + [W] * 4] * 4)
    with gfx.rotozoom(quadrants, 90, smooth=False) as out:
        assert (out.width, out.height, out.format) == (8, 8, RGBA32)
        rows = rows_of(out)
    assert [rows[2][2], rows[2][5], rows[5][2], rows[5][5]] == [G, W, R, B]
    assert rows_of(gfx.rotozoom(quadrants, 0, smooth=False)) == rows_of(quadrants)
    big = gfx.rotozoom(quadrants, angle=45.0, zoom=1.5, smooth=True)
    assert big.width == big.height == 18
    assert rows_of(big)[0][0] == CLEAR
    assert rows_of(big)[9][3][0] == 255


@needs_gfx
def test_rotozoom_keeps_odd_and_thin_surfaces() -> None:
    def visible(width: int, height: int, *args: Any, **kwargs: Any) -> int:
        out = gfx.rotozoom(rgba([[W] * width] * height), *args, **kwargs)
        return sum(pixel[3] > 0 for row in rows_of(out) for pixel in row)

    # SDL3_gfx alone crops odd sides and draws nothing of thin surfaces.
    assert visible(3, 3, 90, 10, smooth=False) in range(850, 951)
    assert visible(5, 2, 180, 10, smooth=False) in range(950, 1051)
    assert visible(50, 1, 45) > 30
    assert visible(1, 50, 45) > 30
    assert visible(1, 1, 45) > 0


@needs_gfx
def test_zoom() -> None:
    surface = rgba([[R, G], [B, W]])
    doubled = gfx.zoom(surface, 2, 2, smooth=False)
    assert rows_of(doubled) == [[R, R, G, G]] * 2 + [[B, B, W, W]] * 2
    assert rows_of(gfx.zoom(surface, -1, 1, smooth=False)) == [[G, R], [W, B]]
    assert rows_of(gfx.zoom(surface, 1, -1, smooth=False)) == [[B, W], [R, G]]
    smooth = rows_of(gfx.zoom(rgba([[CLEAR, W]] * 2), 4, 1))
    assert [p[3] for p in smooth[0]] == sorted(p[3] for p in smooth[0])
    tiny = gfx.zoom(surface, 0.001, 0.001)
    assert (tiny.width, tiny.height) == (1, 1)
    assert gfx.zoom(surface, 0.001, 50).height == 100
    # The guard rows that SDL3_gfx hides must not be part of the view.
    assert memoryview(doubled).shape == (4, 4, 4)


@needs_gfx
def test_shrink() -> None:
    surface = rgba([[R, G, W], [B, W, W], [W, W, W]])
    out = gfx.shrink(surface, 2, 2)
    assert rows_of(out) == [[(127, 127, 127, 255)]]
    assert rows_of(gfx.shrink(surface, 1, 1)) == rows_of(surface)
    for factors in ((0, 1), (1, 0), (-1, 1), (4, 1), (1, 4)):
        with pytest.raises(ValueError):
            gfx.shrink(surface, *factors)
    with sdl3.Surface(16384, 600) as large, pytest.raises(ValueError, match="too large"):
        gfx.shrink(large, 16384, 600)


@needs_gfx
@pytest.mark.parametrize("name", ["rotozoom", "zoom", "shrink"])
def test_surface_formats_and_lifetime(name: str) -> None:
    function: Callable[..., sdl3.Surface] = getattr(gfx, name)
    args = {"rotozoom": (30,), "zoom": (2, 2), "shrink": (2, 2)}[name]
    pixelformats = {
        "RGB24": 0x17101803,
        "RGB565": 0x15151002,
        "ARGB4444": 0x15321002,
        "XRGB8888": 0x16161804,
        "XRGB2101010": 0x16172004,
        "RGBA64_FLOAT": 0x1A204008,
        "RGB332": 0x14110801,
        "INDEX8": 0x13000801,
        "INDEX1LSB": 0x11100100,
    }
    for fmt_name, fmt in pixelformats.items():
        with sdl3.Surface(7, 5, fmt) as surface:
            try:
                out = function(surface, *args)
            except sdl3.SdlError:
                # Without a palette these cannot be converted; SDL3_gfx would crash.
                assert fmt_name.startswith("INDEX")
                continue
            assert out.format == RGBA32
            out.close()
    surface = sdl3.Surface(4, 4)
    view = memoryview(surface)
    assert function(surface, *args).width > 0
    view.release()
    surface.close()
    with pytest.raises(ValueError, match="closed"):
        function(surface, *args)
    with pytest.raises(ValueError, match="empty"):
        function(sdl3.Surface(0, 4), *args)
    with pytest.raises(TypeError):
        function(None, *args)
    alive = sdl3.Surface(4, 4)
    sdl3.quit()
    with pytest.raises(ValueError, match="closed"):
        function(alive, *args)


@needs_gfx
def test_output_size_is_capped() -> None:
    surface = sdl3.Surface(100, 100)
    for zoom in (0, -1, 0.0001, 200, 16384, 1e300, math.inf, math.nan):
        with pytest.raises(ValueError):
            gfx.rotozoom(surface, 30, zoom)
        with pytest.raises(ValueError):
            gfx.zoom(surface, zoom if zoom != -1 else 0, 1)
    with pytest.raises(ValueError):
        gfx.zoom(surface, 100, 100)  # 100 million pixels
    for angle in (math.inf, math.nan):
        with pytest.raises(ValueError, match="angle"):
            gfx.rotozoom(surface, angle)
    with sdl3.Surface(16385, 1) as wide, pytest.raises(ValueError, match="16384"):
        gfx.zoom(wide, 0.1, 1)
    assert gfx.rotozoom(surface, 1e300).width > 0


@needs_gfx
def test_threads_share_a_renderer(renderer: sdl3.Renderer) -> None:
    errors: list[BaseException] = []
    surface = sdl3.Surface(20, 20)

    def work(points: int) -> None:
        shape = [(32 + 9 * math.cos(i), 32 + 9 * math.sin(i)) for i in range(points)]
        try:
            for _ in range(40):
                gfx.polygon(renderer, shape, WHITE, filled=True)
                gfx.pie(renderer, 32, 32, points, 0, 200, WHITE, filled=True)
                gfx.rotozoom(surface, points).close()
        except BaseException as exc:
            errors.append(exc)

    threads = [threading.Thread(target=work, args=(n,)) for n in (3, 40, 300, 900)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    assert not errors


@needs_gfx
def test_fps_manager() -> None:
    fps = gfx.FPSManager(target=100)
    assert isinstance(fps, Clock)
    assert gfx.FPSManager().target_fps == 60
    fps.delay()
    start = time.perf_counter()
    for _ in range(5):
        assert fps.delay() > 0
    assert time.perf_counter() - start >= 0.045
    assert fps.frame_count == 5
    assert repr(fps).startswith("<FPSManager target_fps=100")
    with pytest.raises(ValueError):
        gfx.FPSManager(target=0)


@needs_gfx
def test_namespace() -> None:
    assert not [name for name in dir(sdl3) if name.startswith(("gfx_", "_gfx"))]
    assert all(hasattr(gfx, name) for name in gfx.__all__)
