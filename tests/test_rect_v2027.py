"""Tests for the shared geometry and color types and parsers (issue #56)."""

# ruff: noqa: ARG001, PT011, TC003 - fixtures by name; exception types are the contract

from __future__ import annotations

import copy
import importlib
import json
import os
import pickle
from collections.abc import Iterator
from pathlib import Path
from types import SimpleNamespace
from typing import Any, Callable

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3 import rect
from sdl3.rect import Color, FColor, FPoint, FRect, Point, Rect, RectTuple, Vertex

FONT = Path(__file__).parents[1] / "examples/assets/fonts/NotoSans-Regular.ttf"


@pytest.fixture
def window() -> Iterator[sdl3.Window]:
    try:
        sdl3.init(sdl3.INIT_VIDEO)
    except sdl3.SdlError as exc:
        pytest.skip(f"video unavailable: {exc}")
    with sdl3.Window("rect-v2027", 64, 64) as win:
        yield win
    sdl3.quit()


@pytest.fixture
def renderer(window: sdl3.Window) -> Iterator[sdl3.Renderer]:
    try:
        ren = sdl3.Renderer(window, "software")
    except sdl3.SdlError as exc:
        pytest.skip(f"renderer unavailable: {exc}")
    with ren:
        yield ren


def forms(cls: Callable[..., Any], **fields: Any) -> list[Any]:
    """Every accepted spelling of the same value."""
    values = tuple(fields.values())
    return [
        cls(**fields),
        values,
        list(values),
        fields,
        dict(reversed(list(fields.items()))),
        SimpleNamespace(**fields),
        iter(values),
    ]


# --- Python types -----------------------------------------------------------


@pytest.mark.parametrize(
    ("value", "expected"),
    [
        (Point(1, 2), {"x": 1, "y": 2}),
        (FPoint(1.5, 2.5), {"x": 1.5, "y": 2.5}),
        (Rect(1, 2, 3, 4), {"x": 1, "y": 2, "w": 3, "h": 4}),
        (FRect(1.5, 2, 3, 4), {"x": 1.5, "y": 2, "w": 3, "h": 4}),
        (Color(1, 2, 3), {"r": 1, "g": 2, "b": 3, "a": 255}),
        (FColor(0.1, 0.2, 0.3), {"r": 0.1, "g": 0.2, "b": 0.3, "a": 1.0}),
        (Vertex((0, 0), (1, 1, 1)), {"position": (0, 0), "color": (1, 1, 1), "tex_coord": None}),
        (rect.PointTuple(1, 2), {"x": 1, "y": 2}),
        (rect.FPointTuple(1.5, 2.5), {"x": 1.5, "y": 2.5}),
        (RectTuple(1, 2, 3, 4), {"x": 1, "y": 2, "w": 3, "h": 4}),
        (rect.ColorTuple(1, 2, 3, 4), {"r": 1, "g": 2, "b": 3, "a": 4}),
    ],
)
def test_sequence_and_dict(value: Any, expected: dict[str, Any]) -> None:
    values = tuple(expected.values())
    assert value.as_dict() == expected
    assert value.as_tuple() == values
    assert type(value.as_tuple()) is tuple
    assert tuple(value) == values
    assert len(value) == len(values)
    assert value[0] == values[0]
    assert value[-1] == values[-1]
    assert value[:2] == values[:2]
    with pytest.raises(IndexError):
        value[len(values)]
    assert type(value)(**expected) == value
    assert copy.deepcopy(value) == value
    assert pickle.loads(pickle.dumps(value)) == value


@pytest.mark.parametrize("cls", [Rect, FRect, RectTuple])
def test_rect_operations(cls: Callable[..., Any]) -> None:
    r = cls(0, 0, 10, 10)
    assert r.center == FPoint(5.0, 5.0)
    for other in [*forms(Rect, x=5, y=5, w=10, h=10)[:-1], RectTuple(5, 5, 10, 10)]:
        assert r.intersects(other)
        assert r.intersection(other) == cls(5, 5, 5, 5)
        assert type(r.intersection(other)) is cls
        assert r.union(other) == cls(0, 0, 15, 15)
        assert type(r.union(other)) is cls
    assert not r.intersects((10, 0, 5, 5))
    assert r.intersection((20, 20, 1, 1)) is None
    # Float operands are not truncated.
    assert r.intersects(FRect(9.5, 9.5, 1.0, 1.0))
    assert r.intersection((9.5, 0, 1, 1)) == cls(9.5, 0, 0.5, 1)
    for point in forms(Point, x=9, y=0):
        assert r.contains(point)
    assert not r.contains((10, 0))
    empty = cls(3, 3, 0, 5)
    assert not empty.contains((3, 3))
    assert not empty.intersects(r)
    assert tuple(empty.union((1, 2, 3, 4))) == (1, 2, 3, 4)
    assert r.union((50, 50, 0, 0)) == r
    for bad in ((1, 2, 3), {"x": 1}, {"x": 1, "y": 1, "w": 1, "h": 1, "z": 1}):
        with pytest.raises(ValueError):
            r.intersects(bad)


def test_empty_union_keeps_other() -> None:
    other = FRect(1.5, 2.5, 3.0, 4.0)
    assert Rect().union(other) is other


def test_from_hex() -> None:
    for text, expected in {
        "#ff8000": (255, 128, 0, 255),
        "FF800040": (255, 128, 0, 64),
        "#f80": (255, 136, 0, 255),
        "#f804": (255, 136, 0, 68),
    }.items():
        assert Color.from_hex(text) == Color(*expected)
    for bad in (
        "",
        "#",
        "#ff",
        "#fffff",
        "#gg0000",
        "##ff8000",
        " #ff8000",
        "#+f8_00",
        "#ff8000\n",
    ):
        with pytest.raises(ValueError, match="invalid hex color"):
            Color.from_hex(bad)


# --- Renderer ---------------------------------------------------------------


@pytest.mark.parametrize("name", ["clip_rect", "viewport"])
def test_rect_properties(renderer: sdl3.Renderer, name: str) -> None:
    for value in forms(Rect, x=1, y=2, w=30, h=40):
        setattr(renderer, name, None)
        setattr(renderer, name, value)
        result = getattr(renderer, name)
        assert result == (1, 2, 30, 40)
        assert isinstance(result, RectTuple)
        setattr(renderer, name, result)  # round trip
        assert getattr(renderer, name) == result
    assert result.w == 30
    assert result.center == FPoint(16.0, 22.0)
    assert str(result) == "(1, 2, 30, 40)"
    assert f"{result}" == "(1, 2, 30, 40)"
    assert json.dumps(result) == "[1, 2, 30, 40]"
    assert hash(result) == hash((1, 2, 30, 40))
    bad: Any
    for bad in (
        (1, 2, 3),
        {"x": 1, "y": 2, "w": 3},
        {"x": 1, "y": 2, "w": 3, "h": 4, "width": 5},
        {"left": 1, "y": 2, "w": 3, "h": 4},
        Rect(0, 0, -1, 1),
        Point(1, 2),
    ):
        with pytest.raises(ValueError):
            setattr(renderer, name, bad)
    for bad in (5, FRect(1, 2, 3.5, 4), ("a", 0, 1, 1), SimpleNamespace(x=1, y=2, w=3), object()):
        with pytest.raises(TypeError):
            setattr(renderer, name, bad)
    with pytest.raises(OverflowError):
        setattr(renderer, name, (1 << 31, 0, 1, 1))
    assert getattr(renderer, name) == (1, 2, 30, 40)


def test_error_messages(renderer: sdl3.Renderer) -> None:
    with pytest.raises(ValueError, match="clip_rect is missing the key 'h'"):
        renderer.clip_rect = {"x": 1, "y": 2, "w": 3}
    with pytest.raises(ValueError, match=r"clip_rect has unknown keys.*width"):
        renderer.clip_rect = {"x": 1, "y": 2, "w": 3, "h": 4, "width": 5}
    with pytest.raises(ValueError, match="viewport must have exactly 4 values"):
        renderer.viewport = (1, 2)
    with pytest.raises(TypeError, match="attribute 'h'"):
        renderer.viewport = SimpleNamespace(x=1, y=2, w=3)  # type: ignore[assignment]


def test_attribute_errors_propagate(renderer: sdl3.Renderer) -> None:
    class Broken:
        @property
        def x(self) -> int:
            raise RuntimeError("boom")

    with pytest.raises(RuntimeError, match="boom"):
        renderer.viewport = Broken()  # type: ignore[assignment]


def test_draw_color(renderer: sdl3.Renderer) -> None:
    for value in [
        *forms(Color, r=255, g=128, b=0, a=200),
        rect.ColorTuple(255, 128, 0, 200),
        FColor(1.0, 128 / 255, 0.0, 200 / 255),
    ]:
        renderer.draw_color = (0, 0, 0, 0)
        renderer.draw_color = value
        assert renderer.draw_color == (255, 128, 0, 200)
    color = renderer.draw_color
    assert isinstance(color, rect.ColorTuple)
    assert color.g == 128
    for opaque in forms(Color, r=1, g=2, b=3):
        renderer.draw_color = opaque
        assert renderer.draw_color == (1, 2, 3, 255)
    renderer.draw_color = FColor(0.5, 1, 0)
    assert renderer.draw_color == (128, 255, 0, 255)
    bad: Any
    for bad in (
        Color(256, 0, 0),
        FColor(1.5, 0, 0),
        FColor(-0.1, 0, 0),
        FColor(float("nan"), 0, 0),
        {"r": 1, "g": 2},
        {"r": 1, "g": 2, "b": 3, "alpha": 4},
        (1, 2),
    ):
        with pytest.raises(ValueError):
            renderer.draw_color = bad
    for bad in (7, SimpleNamespace(r=1, g=2), None):
        with pytest.raises(TypeError):
            renderer.draw_color = bad
    assert renderer.draw_color == (128, 255, 0, 255)


def test_clear_color(renderer: sdl3.Renderer) -> None:
    for value in forms(Color, r=9, g=8, b=7):
        renderer.clear(0, 0, 0)
        renderer.clear(value)
        assert renderer.draw_color == (9, 8, 7, 255)
    renderer.clear(color=Color(1, 2, 3, 4))
    assert renderer.draw_color == (1, 2, 3, 4)
    renderer.clear(r=5, g=6, b=7)
    assert renderer.draw_color == (5, 6, 7, 255)
    with pytest.raises(TypeError):
        renderer.clear(1)  # type: ignore[call-overload]
    with pytest.raises(TypeError):
        renderer.clear((1, 2, 3), 4)  # type: ignore[call-overload]


def test_rect_drawing(renderer: sdl3.Renderer) -> None:
    for draw in (renderer.fill_rect, renderer.draw_rect):
        draw(1, 2, 3, 4)
        draw(1, 2, w=3, h=4)
        draw(x=1, y=2, w=3, h=4)
        for value in forms(FRect, x=1.5, y=2, w=3, h=4):
            draw(value)
        draw(rect=Rect(1, 2, 3, 4))
        for bad in ((1, 2, 3), {"x": 1}):
            with pytest.raises(ValueError):
                draw(bad)
        with pytest.raises(TypeError):
            draw()  # type: ignore[call-overload]
        with pytest.raises(TypeError):
            draw(1)  # type: ignore[call-overload]
        with pytest.raises(TypeError):
            draw(x=1)  # type: ignore[call-overload]
        with pytest.raises(TypeError):
            draw(1, 2, 3)  # type: ignore[call-overload]
        with pytest.raises(TypeError):
            draw((1, 2, 3, 4), 5)  # type: ignore[call-overload]
    renderer.close()
    with pytest.raises(ValueError, match="destroyed"):
        renderer.fill_rect(Rect(1, 2, 3, 4))


def test_points_and_lines(renderer: sdl3.Renderer) -> None:
    renderer.draw_point(1, 2)
    renderer.draw_point(x=1, y=2)
    renderer.draw_point(point=Point(1, 2))
    for value in forms(FPoint, x=5, y=8):
        renderer.draw_point(value)
    renderer.draw_points(forms(FPoint, x=5, y=8))  # type: ignore[arg-type]
    renderer.draw_lines(forms(Point, x=5, y=8))  # type: ignore[arg-type]
    renderer.draw_line(0, 0, 5, y2=5)
    renderer.draw_line((0, 0), Point(5, 5))
    renderer.draw_line({"x": 0, "y": 0}, end=[5, 5])
    renderer.draw_line(start=(0, 0), end=(5, 5))
    for bad in ((1,), {"x": 1}, {"x": 1, "z": 2}, Rect(1, 2, 3, 4)):
        with pytest.raises(ValueError):
            renderer.draw_point(bad)
        with pytest.raises(ValueError):
            renderer.draw_points([bad])
        with pytest.raises(ValueError):
            renderer.draw_line((0, 0), bad)
    with pytest.raises(ValueError, match="finite"):
        renderer.draw_points([FPoint(float("inf"), 0)])
    for args in ((1, 2), (1, 2, 3), (1,)):
        with pytest.raises(TypeError):
            renderer.draw_line(*args)


def test_scale_and_texture_source(renderer: sdl3.Renderer) -> None:
    for value in forms(FPoint, x=2, y=3):
        renderer.scale = (1, 1)
        renderer.scale = value
        assert renderer.scale == (2.0, 3.0)
    assert renderer.scale.y == 3.0
    with renderer.create_texture(8, 8) as texture:
        for src in forms(Rect, x=0, y=0, w=4, h=4):
            renderer.draw_texture(texture, 1, 1, src=src)
        renderer.draw_texture(texture, src=None)
        for bad in ((1, 2, 3), {"x": 0}):
            with pytest.raises(ValueError):
                renderer.draw_texture(texture, src=bad)


def test_vertices(renderer: sdl3.Renderer) -> None:
    position, color, uv = FPoint(1, 2), Color(255, 0, 0), (0, 0)
    vertices: list[Any] = [
        Vertex(position, color),
        Vertex(position, color, uv),
        {"position": position, "color": color},
        {"position": {"x": 1, "y": 2}, "color": FColor(1, 0, 0), "tex_coord": uv},
        SimpleNamespace(position=position, color=color),
        ((1, 2), (1.0, 0.0, 0.0)),
    ]
    renderer.draw_geometry(vertices)
    with renderer.create_texture(4, 4) as texture:
        renderer.draw_geometry([Vertex(position, color, uv)] * 3, texture=texture)
        for untextured in (vertices[0], vertices[2], vertices[4], vertices[5]):
            with pytest.raises(ValueError, match="tex_coord"):
                renderer.draw_geometry([untextured] * 3, texture=texture)
    for bad in (
        {"position": position},
        {"position": position, "color": color, "uv": uv},
        Vertex(position, Color(256, 0, 0)),
        Vertex(position, FColor(float("nan"), 0, 0)),
        Vertex((1, 2, 3), color),
    ):
        with pytest.raises(ValueError):
            renderer.draw_geometry([bad] * 3)
    with pytest.raises(TypeError):
        renderer.draw_geometry([Vertex(1, color)] * 3)  # type: ignore[arg-type]


# --- Window, displays, text input, text -------------------------------------


def test_window_and_displays(window: sdl3.Window) -> None:
    for value in forms(Point, x=10, y=20):
        window.position = (0, 0)
        window.position = value
        assert window.position == (10, 20)
    assert isinstance(window.position, rect.PointTuple)
    assert window.position.y == 20
    for bad in ((1,), {"x": 1}):
        with pytest.raises(ValueError):
            window.position = bad
    display = sdl3.get_primary_display()
    for query in (sdl3.get_display_bounds, sdl3.get_display_usable_bounds):
        bounds = query(display)
        assert isinstance(bounds, RectTuple)
        assert bounds.contains(bounds.center)
    for area in forms(Rect, x=1, y=2, w=3, h=4):
        sdl3.set_text_input_area(window, area)


@pytest.mark.skipif(not FONT.exists(), reason="font asset missing")
def test_text_color(window: sdl3.Window) -> None:
    try:
        ttf = importlib.import_module("sdl3.ttf")
    except ImportError:
        pytest.skip("built without sdl3.ttf")

    def rendered(color: Any) -> bytes:
        with font.render_text("Hi", color) as surface:
            return memoryview(surface).tobytes()

    with ttf.Font(FONT, 16) as font:
        expected = rendered((255, 128, 0))
        assert expected != rendered(None)
        assert rendered(None) == rendered(Color(255, 255, 255))
        for value in [*forms(Color, r=255, g=128, b=0), FColor(1.0, 128 / 255, 0.0)]:
            assert rendered(value) == expected
        for bad in ((1, 2), {"r": 1}, Color(300, 0, 0)):
            with pytest.raises(ValueError):
                font.render_text("Hi", bad)
        with pytest.raises(TypeError):
            font.render_text("Hi", 5)
