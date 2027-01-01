from __future__ import annotations

import os
from typing import TYPE_CHECKING

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

if TYPE_CHECKING:
    from collections.abc import Iterator


@pytest.fixture
def video() -> Iterator[None]:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        yield
    finally:
        sdl3.quit()


def test_constants() -> None:
    assert sdl3.SCANCODE_UNKNOWN == 0
    assert sdl3.SCANCODE_A == 4
    assert sdl3.SCANCODE_LSHIFT == 225
    assert len([n for n in dir(sdl3) if n.startswith("SCANCODE_")]) == 248
    assert len([n for n in dir(sdl3) if n.startswith("KMOD_")]) == 18
    assert sdl3.KMOD_NONE == 0
    assert sdl3.KMOD_SHIFT == sdl3.KMOD_LSHIFT | sdl3.KMOD_RSHIFT
    assert sdl3.KMOD_CTRL == sdl3.KMOD_LCTRL | sdl3.KMOD_RCTRL


@pytest.mark.usefixtures("video")
def test_mod_state() -> None:
    previous = sdl3.get_mod_state()
    try:
        sdl3.set_mod_state(sdl3.KMOD_LSHIFT | sdl3.KMOD_CAPS)
        assert sdl3.get_mod_state() == sdl3.KMOD_LSHIFT | sdl3.KMOD_CAPS
        sdl3.set_mod_state(modstate=sdl3.KMOD_NONE)
        assert sdl3.get_mod_state() == sdl3.KMOD_NONE
    finally:
        sdl3.set_mod_state(previous)


@pytest.mark.usefixtures("video")
def test_names_and_conversion() -> None:
    assert sdl3.get_key_name(sdl3.K_A) == "A"
    assert sdl3.get_key_name(sdl3.K_RETURN) == "Return"
    assert sdl3.get_scancode_name(sdl3.SCANCODE_LSHIFT) == "Left Shift"
    assert sdl3.get_scancode_name(sdl3.SCANCODE_UNKNOWN) == ""
    assert sdl3.get_key_from_scancode(sdl3.SCANCODE_A) == sdl3.K_A
    assert sdl3.get_key_from_scancode(sdl3.SCANCODE_1, sdl3.KMOD_SHIFT) == sdl3.K_EXCLAIM
    assert sdl3.get_key_from_scancode(sdl3.SCANCODE_1, sdl3.KMOD_SHIFT, True) == sdl3.K_1
    assert sdl3.get_scancode_from_key(sdl3.K_A) == (sdl3.SCANCODE_A, sdl3.KMOD_NONE)
    scancode, mod = sdl3.get_scancode_from_key(sdl3.K_EXCLAIM)
    assert scancode == sdl3.SCANCODE_1
    assert mod & sdl3.KMOD_SHIFT
    assert sdl3.get_scancode_from_key(sdl3.K_UNKNOWN)[0] == sdl3.SCANCODE_UNKNOWN


@pytest.mark.parametrize("value", [-1, 2**32])
def test_out_of_range(value: int) -> None:
    for function in (
        sdl3.set_mod_state,
        sdl3.get_key_name,
        sdl3.get_scancode_name,
        sdl3.get_key_from_scancode,
        sdl3.get_scancode_from_key,
    ):
        with pytest.raises(ValueError, match="range"):
            function(value)
    with pytest.raises(ValueError, match="range"):
        sdl3.get_key_from_scancode(sdl3.SCANCODE_A, value)
    with pytest.raises(ValueError, match="range"):
        sdl3.get_scancode_name(512)
    with pytest.raises(ValueError, match="range"):
        sdl3.set_mod_state(2**16)


@pytest.mark.usefixtures("video")
def test_text_input() -> None:
    with sdl3.Window("text", 64, 64) as window:
        sdl3.stop_text_input(window)
        assert sdl3.text_input_active(window) is False
        sdl3.start_text_input(window)
        assert sdl3.text_input_active(window) is True
        sdl3.set_text_input_area(window, (1, 2, 30, 10), 5)
        sdl3.set_text_input_area(window=window, rect=[0, 0, 8, 8])
        sdl3.set_text_input_area(window, None)
        with pytest.raises(ValueError, match="4 values"):
            sdl3.set_text_input_area(window, (1, 2, 3))
        with pytest.raises(TypeError):
            sdl3.set_text_input_area(window, 5)  # type: ignore[arg-type]
        with pytest.raises(OverflowError):
            sdl3.set_text_input_area(window, (2**40, 0, 1, 1))
        sdl3.stop_text_input(window)
        assert sdl3.text_input_active(window) is False


def _calls(window: object) -> None:
    for function in (sdl3.start_text_input, sdl3.stop_text_input, sdl3.text_input_active):
        with pytest.raises((TypeError, ValueError)):
            function(window)  # type: ignore[arg-type]
    with pytest.raises((TypeError, ValueError)):
        sdl3.set_text_input_area(window, None)  # type: ignore[arg-type]


def test_text_input_invalid_window() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        closed = sdl3.Window("closed", 64, 64)
        closed.close()
        _calls(closed)
        _calls(object())
        stale = sdl3.Window("stale", 64, 64)
    finally:
        sdl3.quit()
    _calls(stale)
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        with pytest.raises(ValueError, match="closed"):
            sdl3.text_input_active(stale)
    finally:
        sdl3.quit()
