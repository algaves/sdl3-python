from __future__ import annotations

import contextlib
import importlib
import os
from typing import TYPE_CHECKING, Any

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

if TYPE_CHECKING:
    from collections.abc import Iterator

BOOL_PROPS = ["fullscreen", "resizable", "bordered", "mouse_grab", "keyboard_grab"]
PROPS = [*BOOL_PROPS, "minimum_size", "maximum_size", "opacity"]
DISPLAY_QUERIES = [
    sdl3.get_display_name,
    sdl3.get_display_bounds,
    sdl3.get_display_usable_bounds,
    sdl3.get_display_content_scale,
    sdl3.get_current_display_mode,
    sdl3.get_fullscreen_display_modes,
]


@pytest.fixture
def video() -> Iterator[None]:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        yield
    finally:
        sdl3.quit()


@pytest.mark.usefixtures("video")
def test_displays() -> None:
    ids = sdl3.get_displays()
    assert ids
    primary = sdl3.get_primary_display()
    assert primary in ids
    assert isinstance(sdl3.get_display_name(primary), str)
    for bounds in (sdl3.get_display_bounds(primary), sdl3.get_display_usable_bounds(primary)):
        assert len(bounds) == 4
        assert min(bounds[2:]) > 0
    assert sdl3.get_display_content_scale(primary) > 0
    mode = sdl3.get_current_display_mode(primary)
    assert isinstance(mode, sdl3.DisplayMode)
    assert mode.display_id == primary
    assert min(mode.width, mode.height) > 0
    modes = sdl3.get_fullscreen_display_modes(primary)
    assert all(isinstance(m, sdl3.DisplayMode) for m in modes)
    with pytest.raises(AttributeError):
        mode.width = 1  # type: ignore[misc]


@pytest.mark.usefixtures("video")
@pytest.mark.parametrize("query", DISPLAY_QUERIES)
def test_display_errors(query: Any) -> None:
    with pytest.raises(sdl3.SdlError):
        query(999999)
    with pytest.raises(OverflowError):
        query(-1)
    with pytest.raises(OverflowError):
        query(2**32)
    with pytest.raises(TypeError):
        query("1")


def test_displays_without_video() -> None:
    sdl3.quit()
    with pytest.raises(sdl3.SdlError):
        sdl3.get_displays()
    with pytest.raises(sdl3.SdlError):
        sdl3.get_primary_display()
    for query in DISPLAY_QUERIES:
        with pytest.raises(sdl3.SdlError):
            query(1)


@pytest.mark.usefixtures("video")
def test_size_limits() -> None:
    with sdl3.Window("limits", 320, 240) as window:
        assert window.minimum_size == (0, 0)
        window.minimum_size = (100, 80)
        window.maximum_size = (640, 480)
        assert window.minimum_size == (100, 80)
        assert window.maximum_size == (640, 480)
        with pytest.raises(sdl3.SdlError):
            window.minimum_size = (1000, 1000)
        with pytest.raises(sdl3.SdlError):
            window.maximum_size = (-1, -1)
        with pytest.raises(ValueError, match="2 values"):
            window.minimum_size = (1,)  # type: ignore[assignment]
        with pytest.raises(TypeError):
            window.maximum_size = 5  # type: ignore[assignment]


@pytest.mark.usefixtures("video")
def test_window_state() -> None:
    with sdl3.Window("state", 320, 240) as window:
        assert window.opacity == 1.0
        assert window.bordered is True
        assert window.resizable is False
        for name in BOOL_PROPS:
            assert isinstance(getattr(window, name), bool)
        # The dummy driver lacks some of these hooks; only SdlError is acceptable then.
        for name, value in [("resizable", True), ("bordered", False), ("fullscreen", True)]:
            with contextlib.suppress(sdl3.SdlError):
                setattr(window, name, value)
                assert getattr(window, name) is value
        with contextlib.suppress(sdl3.SdlError):
            window.opacity = 0.5
            assert window.opacity == pytest.approx(0.5)
        # Grabs only read True with input focus, so just exercise the calls.
        for name in ("mouse_grab", "keyboard_grab"):
            setattr(window, name, True)
            assert isinstance(getattr(window, name), bool)
            setattr(window, name, False)
            assert getattr(window, name) is False
        with pytest.raises(TypeError):
            window.opacity = "opaque"  # type: ignore[assignment]
        for name in PROPS:
            with pytest.raises(AttributeError):
                delattr(window, name)


@pytest.mark.usefixtures("video")
@pytest.mark.parametrize("how", ["close", "quit"])
def test_dead_window(how: str) -> None:
    window = sdl3.Window("dead", 64, 64)
    if how == "close":
        window.close()
    else:
        sdl3.quit()
    for name in PROPS:
        with pytest.raises(ValueError, match="closed"):
            getattr(window, name)
        value: Any = (1, 1) if name.endswith("_size") else 1
        with pytest.raises(ValueError, match="closed"):
            setattr(window, name, value)
    with pytest.raises(TypeError):
        window.set_icon(object())  # type: ignore[arg-type]
    with pytest.raises(ValueError, match="closed"):
        sdl3.Renderer(window)


@pytest.mark.usefixtures("video")
def test_set_icon(tmp_path: Any) -> None:
    try:
        image = importlib.import_module("sdl3.image")
    except ImportError as exc:
        pytest.skip(str(exc))
    path = tmp_path / "icon.svg"
    path.write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8">'
        '<rect width="8" height="8" fill="red"/></svg>'
    )
    try:
        surface = image.load(str(path))
    except (ImportError, sdl3.SdlError) as exc:
        pytest.skip(f"cannot create a Surface: {exc}")
    with sdl3.Window("icon", 64, 64) as window:
        with pytest.raises(TypeError):
            window.set_icon(None)  # type: ignore[arg-type]
        with contextlib.suppress(sdl3.SdlError):  # unsupported by the dummy driver
            window.set_icon(surface)
        surface.close()
        with pytest.raises(ValueError, match="Surface is closed"):
            window.set_icon(surface)
    surface = image.load(str(path))
    with pytest.raises(ValueError, match="Window is closed"):
        window.set_icon(surface)
    sdl3.quit()
    with pytest.raises(ValueError, match="Window is closed"):
        window.set_icon(surface)
