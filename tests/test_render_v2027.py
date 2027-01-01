"""Tests for the v2027a0 sdl3.Renderer additions (dummy video driver)."""

# ruff: noqa: ARG001, PT011, TC003 - fixtures by name; exception types are the contract

from __future__ import annotations

import gc
import os
from collections.abc import Iterator

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3.blendmode import BlendMode

RED = (1.0, 0.0, 0.0)
TRIANGLE = [((0, 0), RED), ((10, 0), RED), ((0, 10), RED)]
UV_TRIANGLE = [(pos, color, (0.0, 0.0)) for pos, color in TRIANGLE]


@pytest.fixture
def video() -> Iterator[None]:
    try:
        sdl3.init(sdl3.INIT_VIDEO)
    except sdl3.SdlError as exc:
        pytest.skip(f"video unavailable: {exc}")
    yield
    sdl3.quit()


def make_renderer() -> tuple[sdl3.Window, sdl3.Renderer]:
    window = sdl3.Window("render-v2027", 64, 64)
    try:
        return window, sdl3.Renderer(window, "software")
    except sdl3.SdlError as exc:
        pytest.skip(f"renderer unavailable: {exc}")


@pytest.fixture
def renderer(video: None) -> Iterator[sdl3.Renderer]:
    window, ren = make_renderer()
    with window, ren:
        yield ren


def test_blend_mode(renderer: sdl3.Renderer) -> None:
    renderer.blend_mode = BlendMode.ADD
    assert renderer.blend_mode == BlendMode.ADD
    for bad in (BlendMode.INVALID, 1 << 40):
        with pytest.raises(ValueError):
            renderer.blend_mode = bad
    with pytest.raises(OverflowError):
        renderer.blend_mode = -1
    with pytest.raises(TypeError):
        renderer.blend_mode = "add"  # type: ignore[assignment]


@pytest.mark.parametrize("name", ["clip_rect", "viewport"])
def test_rects(renderer: sdl3.Renderer, name: str) -> None:
    assert getattr(renderer, name) is None
    setattr(renderer, name, (1, 2, 30, 40))
    assert getattr(renderer, name) == (1, 2, 30, 40)
    setattr(renderer, name, None)
    assert getattr(renderer, name) is None
    for bad in ((1, 2, 3), (0, 0, -1, 5)):
        with pytest.raises(ValueError):
            setattr(renderer, name, bad)
    with pytest.raises(TypeError):
        setattr(renderer, name, (0, 0, 1.5, 2))
    with pytest.raises(AttributeError):
        delattr(renderer, name)


def test_scale_presentation_vsync(renderer: sdl3.Renderer) -> None:
    renderer.scale = (2, 3)
    assert renderer.scale == (2.0, 3.0)
    for bad in ((0, 1), (1, -1), (float("nan"), 1), (float("inf"), 1), (1,)):
        with pytest.raises(ValueError):
            renderer.scale = bad

    assert renderer.logical_presentation is None
    mode = sdl3.LOGICAL_PRESENTATION_LETTERBOX
    renderer.logical_presentation = (320, 200, mode)
    assert renderer.logical_presentation == (320, 200, mode)
    renderer.logical_presentation = None
    assert renderer.logical_presentation is None
    for bad_presentation in ((320, 200, 99), (0, 200, mode), (320, 200)):
        with pytest.raises(ValueError):
            renderer.logical_presentation = bad_presentation

    renderer.vsync = sdl3.RENDERER_VSYNC_DISABLED
    assert renderer.vsync == 0
    with pytest.raises(sdl3.SdlError):
        renderer.vsync = -12345
    with pytest.raises(OverflowError):
        renderer.vsync = 1 << 40


def test_target(renderer: sdl3.Renderer) -> None:
    assert renderer.target is None
    texture = renderer.create_texture(16, 8)
    assert texture.size == (16, 8)
    renderer.scale = (2, 2)
    renderer.target = texture
    assert renderer.target is texture
    # View state belongs to the target, not to the renderer.
    assert renderer.scale == (1.0, 1.0)
    renderer.clip_rect = (0, 0, 4, 4)
    renderer.clear(1, 2, 3)
    with pytest.raises(sdl3.SdlError):
        renderer.present()
    renderer.target = None
    assert renderer.target is None
    assert renderer.scale == (2.0, 2.0)
    assert renderer.clip_rect is None
    renderer.draw_texture(texture)
    renderer.present()


def test_closing_current_target(renderer: sdl3.Renderer) -> None:
    texture = renderer.create_texture(16, 16)
    renderer.target = texture
    texture.close()
    assert renderer.target is None
    renderer.clear()
    renderer.present()
    with pytest.raises(ValueError):
        renderer.target = texture


def test_target_is_kept_alive(renderer: sdl3.Renderer) -> None:
    renderer.target = renderer.create_texture(16, 16)
    gc.collect()
    target = renderer.target
    assert target is not None
    assert target.size == (16, 16)
    renderer.fill_rect(0, 0, 4, 4)
    renderer.target = None


def test_target_cycle_is_collected(video: None) -> None:
    window, ren = make_renderer()
    with window:
        ren.target = ren.create_texture(16, 16)
        del ren
        gc.collect()
        # Fails with "already has a Renderer" if the cycle leaked.
        sdl3.Renderer(window, "software").close()


def test_target_requires_target_access(renderer: sdl3.Renderer) -> None:
    static = renderer.create_texture(4, 4, access=sdl3.TEXTUREACCESS_STATIC)
    with pytest.raises(sdl3.SdlError):
        renderer.target = static
    assert renderer.target is None
    with pytest.raises(TypeError):
        renderer.target = 5  # type: ignore[assignment]


def test_create_texture_errors(renderer: sdl3.Renderer) -> None:
    for args in ((0, 4), (4, -1), (4, 4, 7)):
        with pytest.raises(ValueError):
            renderer.create_texture(*args)
    with pytest.raises(sdl3.SdlError):
        renderer.create_texture(1 << 30, 1 << 30)
    with pytest.raises(sdl3.SdlError):
        renderer.create_texture(4, 4, format=12345)


def test_foreign_texture(renderer: sdl3.Renderer) -> None:
    window, other = make_renderer()
    with window, other, other.create_texture(4, 4) as texture:
        with pytest.raises(ValueError, match="different Renderer"):
            renderer.target = texture
        with pytest.raises(ValueError, match="different Renderer"):
            renderer.draw_texture(texture)
        with pytest.raises(ValueError, match="different Renderer"):
            renderer.draw_geometry(UV_TRIANGLE, texture=texture)


def test_renderer_cannot_be_reinitialized(video: None) -> None:
    window, ren = make_renderer()
    with window:
        texture = ren.create_texture(4, 4)
        ren.close()
        with pytest.raises(ValueError, match="already initialized"):
            ren.__init__(window)  # type: ignore[misc]
        with pytest.raises(ValueError):
            _ = texture.size


def test_points_and_lines(renderer: sdl3.Renderer) -> None:
    renderer.draw_point(1, 2)
    renderer.draw_line(0, 0, 10, 10)
    renderer.draw_line(-1e30, -1e30, 1e30, 1e30)
    for draw in (renderer.draw_points, renderer.draw_lines):
        draw([])
        draw([(1, 1)])
        draw(iter([(0, 0), [5, 5], (9, 1)]))
        with pytest.raises(ValueError):
            draw([(1, 2, 3)])
        with pytest.raises(ValueError):
            draw([(float("nan"), 0)])
        with pytest.raises(TypeError):
            draw([1, 2])
        with pytest.raises(TypeError):
            draw(3)  # type: ignore[arg-type]


def test_mutating_input_is_safe(renderer: sdl3.Renderer) -> None:
    points: list[tuple[object, float]] = []

    class Clearing:
        def __float__(self) -> float:
            points.clear()
            return 1.0

    points.extend([(Clearing(), 0.0)] + [(1.0, 1.0)] * 100)
    renderer.draw_lines(points)  # type: ignore[arg-type]


def test_geometry(renderer: sdl3.Renderer) -> None:
    renderer.draw_geometry([])
    renderer.draw_geometry(TRIANGLE)
    renderer.draw_geometry(TRIANGLE, indices=[])
    renderer.draw_geometry(TRIANGLE, [0, 1, 2, 2, 1, 0])
    renderer.draw_geometry([((0, 0), (1, 1, 1, 0.5))] * 3)
    renderer.draw_geometry([((1e30, -1e30), RED), ((-1e30, 0), RED), ((0, 1e30), RED)])
    with renderer.create_texture(4, 4) as texture:
        renderer.draw_geometry(UV_TRIANGLE, texture=texture)
        with pytest.raises(ValueError):  # tex_coord required
            renderer.draw_geometry(TRIANGLE, texture=texture)
    with pytest.raises(ValueError):  # closed texture
        renderer.draw_geometry(UV_TRIANGLE, texture=texture)
    with pytest.raises(TypeError):
        renderer.draw_geometry(UV_TRIANGLE, texture=3)  # type: ignore[arg-type]


@pytest.mark.parametrize("bad", [3, -1, 1 << 80, -(1 << 80)])
def test_geometry_index_range(renderer: sdl3.Renderer, bad: int) -> None:
    with pytest.raises(IndexError):
        renderer.draw_geometry(TRIANGLE, [0, 1, bad])


def test_geometry_bad_sizes(renderer: sdl3.Renderer) -> None:
    with pytest.raises(ValueError, match="multiple of 3"):
        renderer.draw_geometry(TRIANGLE[:2])
    with pytest.raises(ValueError, match="multiple of 3"):
        renderer.draw_geometry(TRIANGLE, [0, 1])
    with pytest.raises(IndexError):
        renderer.draw_geometry([], [0, 0, 0])
    for vertex in (((0, 0),), ((0,), RED), ((0, 0), (1, 1)), ((0, float("inf")), RED)):
        with pytest.raises(ValueError):
            renderer.draw_geometry([vertex] * 3)
    with pytest.raises(TypeError):
        renderer.draw_geometry(TRIANGLE, [0, 1, 2.0])  # type: ignore[list-item]


def use_everything(renderer: sdl3.Renderer) -> None:
    for name in (
        "blend_mode",
        "clip_rect",
        "viewport",
        "scale",
        "logical_presentation",
        "vsync",
        "target",
    ):
        with pytest.raises(ValueError, match="destroyed"):
            getattr(renderer, name)
    for name, value in (
        ("blend_mode", 0),
        ("clip_rect", None),
        ("viewport", None),
        ("scale", (1, 1)),
        ("logical_presentation", None),
        ("vsync", 0),
        ("target", None),
    ):
        with pytest.raises(ValueError, match="destroyed"):
            setattr(renderer, name, value)
    for call in (
        lambda: renderer.create_texture(4, 4),
        lambda: renderer.draw_point(0, 0),
        lambda: renderer.draw_points([(0, 0)]),
        lambda: renderer.draw_line(0, 0, 1, 1),
        lambda: renderer.draw_lines([(0, 0), (1, 1)]),
        lambda: renderer.draw_geometry(TRIANGLE),
    ):
        with pytest.raises(ValueError, match="destroyed"):
            call()


@pytest.mark.parametrize("how", ["renderer", "window", "quit"])
def test_use_after_close(video: None, how: str) -> None:
    window, ren = make_renderer()
    texture = ren.create_texture(8, 8)
    ren.target = texture
    if how == "renderer":
        ren.close()
    elif how == "window":
        window.close()
    else:
        sdl3.quit()
    use_everything(ren)
    with pytest.raises(ValueError):
        _ = texture.size
    ren.close()
    ren.close()
    window.close()
