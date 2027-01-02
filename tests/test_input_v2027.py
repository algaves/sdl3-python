"""sdl3.input edge detection and sdl3.timer.Clock."""

from __future__ import annotations

import os
import subprocess
import sys
from typing import TYPE_CHECKING

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import input as inp
from sdl3 import timer
from sdl3.mouse import MouseButton, MouseState

if TYPE_CHECKING:
    from collections.abc import Iterator

MS = 1_000_000
SECOND = 1_000_000_000


@pytest.fixture(autouse=True)
def video() -> Iterator[None]:
    sdl3.init(sdl3.INIT_VIDEO)
    sdl3.set_mod_state(sdl3.KMOD_NONE)
    sdl3.flush_events()
    try:
        yield
    finally:
        sdl3.quit()


def key(scancode: int, down: bool = True, mod: int = 0) -> sdl3.Event:
    kind = sdl3.EVENT_KEY_DOWN if down else sdl3.EVENT_KEY_UP
    return sdl3.Event(kind, scancode=scancode, mod=mod, down=down)


def button(index: int, down: bool = True, x: int = 0, y: int = 0) -> sdl3.Event:
    kind = sdl3.EVENT_MOUSE_BUTTON_DOWN if down else sdl3.EVENT_MOUSE_BUTTON_UP
    return sdl3.Event(kind, button=index, down=down, x=x, y=y)


def motion(x: int, y: int, xrel: float = 0.0, yrel: float = 0.0) -> sdl3.Event:
    return sdl3.Event(sdl3.EVENT_MOUSE_MOTION, x=x, y=y, xrel=xrel, yrel=yrel)


def frame(state: inp.Input, *events: sdl3.Event) -> None:
    for event in events:
        state.handle_event(event)
    state.update()


def edges(state: inp.Input, name: str) -> tuple[bool, bool, bool]:
    return state.key_pressed(name), state.key_held(name), state.key_released(name)


# Keyboard


def test_pressed_held_released() -> None:
    state = inp.Input()
    state.handle_event(key(sdl3.SCANCODE_A))
    assert edges(state, "a") == (False, False, False)  # not published yet
    state.update()
    assert edges(state, "a") == (True, True, False)
    frame(state)
    assert edges(state, "a") == (False, True, False)
    frame(state, key(sdl3.SCANCODE_A, down=False))
    assert edges(state, "a") == (False, False, True)
    frame(state)
    assert edges(state, "a") == (False, False, False)


def test_tap_within_one_frame_and_repeat() -> None:
    state = inp.Input()
    frame(state, key(sdl3.SCANCODE_A), key(sdl3.SCANCODE_A, down=False))
    assert edges(state, "a") == (True, False, True)
    frame(state, key(sdl3.SCANCODE_A))
    repeat = sdl3.Event(sdl3.EVENT_KEY_DOWN, scancode=sdl3.SCANCODE_A, repeat=True)
    frame(state, repeat)
    assert edges(state, "a") == (False, True, False)


def test_repeat_of_an_unseen_key_is_held_not_pressed() -> None:
    state = inp.Input()
    frame(state, sdl3.Event(sdl3.EVENT_KEY_DOWN, scancode=sdl3.SCANCODE_A, repeat=True))
    assert edges(state, "a") == (False, True, False)


def test_event_attributes() -> None:
    event = motion(1, 2, xrel=-0.5, yrel=3.25)
    assert (event.xrel, event.yrel, event.repeat) == (-0.5, 3.25, False)
    event = sdl3.Event(sdl3.EVENT_KEY_DOWN, repeat=True)
    assert (event.repeat, event.xrel, event.yrel) == (True, 0.0, 0.0)
    with pytest.raises(TypeError, match="does not apply"):
        sdl3.Event(sdl3.EVENT_KEY_DOWN, xrel=1.0)
    with pytest.raises(TypeError, match="does not apply"):
        sdl3.Event(sdl3.EVENT_MOUSE_MOTION, repeat=True)


def test_attribute_access_without_shadowing_builtin_input() -> None:
    if sys.platform == "emscripten":
        pytest.skip("no subprocesses on Emscripten")
    code = (
        "import sdl3\n"
        "assert sdl3.input.Input\n"
        "assert 'input' not in sdl3.__all__\n"
        "builtin = input\n"
        "from sdl3 import *\n"
        "assert input is builtin\n"
    )
    subprocess.run([sys.executable, "-c", code], check=True, timeout=60)


def test_release_of_a_key_never_seen_down_is_ignored() -> None:
    state = inp.Input()
    frame(state, key(sdl3.SCANCODE_A, down=False))
    assert edges(state, "a") == (False, False, False)


@pytest.mark.parametrize(
    ("name", "scancode"),
    [
        ("a", "SCANCODE_A"),
        ("A", "SCANCODE_A"),
        ("1", "SCANCODE_1"),
        ("-", "SCANCODE_MINUS"),
        ("space", "SCANCODE_SPACE"),
        ("left", "SCANCODE_LEFT"),
        ("escape", "SCANCODE_ESCAPE"),
        ("esc", "SCANCODE_ESCAPE"),
        ("enter", "SCANCODE_RETURN"),
        ("return", "SCANCODE_RETURN"),
        ("lshift", "SCANCODE_LSHIFT"),
        ("Left Shift", "SCANCODE_LSHIFT"),
        ("left_shift", "SCANCODE_LSHIFT"),
        ("f5", "SCANCODE_F5"),
        ("keypad 1", "SCANCODE_KP_1"),
    ],
)
def test_key_names(name: str, scancode: str) -> None:
    state = inp.Input()
    code = getattr(sdl3, scancode)
    frame(state, key(code))
    assert state.key_held(name)
    assert state.key_held(code)


@pytest.mark.parametrize("bad", ["", "nokey", "unknown", -1, 512])
def test_invalid_keys(bad: int | str) -> None:
    state = inp.Input()
    for query in (state.key_pressed, state.key_held, state.key_released):
        with pytest.raises(ValueError, match=r"key|scancode"):
            query(bad)
    with pytest.raises(ValueError, match=r"key|scancode"):
        state.axis("a", bad)


def test_axis() -> None:
    state = inp.Input()
    assert state.axis("a", "d") == 0.0
    frame(state, key(sdl3.SCANCODE_D))
    assert state.axis("a", "d") == 1.0
    frame(state, key(sdl3.SCANCODE_A))
    assert state.axis("a", "d") == 0.0
    frame(state, key(sdl3.SCANCODE_D, down=False))
    assert state.axis("a", "d") == -1.0


def test_modifiers() -> None:
    state = inp.Input()
    assert (state.ctrl, state.shift, state.alt, state.gui) == (False, False, False, False)
    mods = sdl3.KMOD_LCTRL | sdl3.KMOD_RSHIFT
    frame(state, key(sdl3.SCANCODE_S, mod=mods))
    assert (state.ctrl, state.shift, state.alt, state.gui) == (True, True, False, False)
    assert state.mods == mods
    frame(state, key(sdl3.SCANCODE_LCTRL, down=False, mod=sdl3.KMOD_LALT | sdl3.KMOD_RGUI))
    assert (state.ctrl, state.shift, state.alt, state.gui) == (False, False, True, True)


def test_initial_modifiers() -> None:
    sdl3.set_mod_state(sdl3.KMOD_LSHIFT)
    assert inp.Input().shift


# Mouse


def test_buttons() -> None:
    state = inp.Input()
    frame(state, button(1, x=3, y=4), button(3), button(3, down=False))
    assert state.mouse_pressed("left")
    assert state.mouse_held(MouseButton.LEFT)
    assert state.mouse_pressed("RIGHT")
    assert state.mouse_released(3)
    assert not state.mouse_held("right")
    assert not state.mouse_pressed("middle")
    frame(state, button(1, down=False, x=5, y=6))
    assert not state.mouse_pressed("left")
    assert state.mouse_released("left")
    assert state.mouse_pos == (5.0, 6.0)
    assert not state.mouse_held("x1")
    assert not state.mouse_held("x2")


@pytest.mark.parametrize("bad", ["", "nose", 0, 33])
def test_invalid_buttons(bad: int | str) -> None:
    state = inp.Input()
    for query in (state.mouse_pressed, state.mouse_held, state.mouse_released):
        with pytest.raises(ValueError, match="mouse button"):
            query(bad)


def test_position_delta_and_wheel() -> None:
    state = inp.Input()
    wheel = sdl3.Event(sdl3.EVENT_MOUSE_WHEEL, wheel_x=0.25, wheel_y=-1.5, mouse_x=99.0)
    frame(state, motion(15, 8, 5, -2), motion(22, 9, 7.5, 1), wheel, wheel)
    assert state.mouse_pos == (22.0, 9.0)
    assert state.mouse_delta == (12.5, -1.0)
    assert state.wheel == (0.5, -3.0)
    frame(state)
    assert state.mouse_pos == (22.0, 9.0)
    assert state.mouse_delta == (0.0, 0.0)
    assert state.wheel == (0.0, 0.0)


def test_delta_with_unchanged_position() -> None:
    # Relative mouse mode: the pointer stays put while the mouse moves.
    state = inp.Input()
    frame(state, motion(10, 10))
    sdl3.push_event(motion(10, 10, 4, -3))
    sdl3.push_event(motion(10, 10, 4, -3))
    for event in sdl3.poll_events():
        state.handle_event(event)
    state.update()
    assert state.mouse_pos == (10.0, 10.0)
    assert state.mouse_delta == (8.0, -6.0)


# Focus


def test_focus_lost_releases_everything_once() -> None:
    state = inp.Input()
    frame(state, key(sdl3.SCANCODE_A, mod=sdl3.KMOD_LSHIFT), button(1), motion(1, 1))
    frame(state, sdl3.Event(sdl3.EVENT_WINDOW_FOCUS_LOST))
    assert edges(state, "a") == (False, False, True)
    assert state.mouse_released("left")
    assert not state.mouse_held("left")
    assert not state.shift
    frame(state, key(sdl3.SCANCODE_A, down=False))
    assert edges(state, "a") == (False, False, False)


def test_focus_moving_between_windows_keeps_keys_held() -> None:
    state = inp.Input()
    frame(state, key(sdl3.SCANCODE_A))
    frame(
        state,
        sdl3.Event(sdl3.EVENT_WINDOW_FOCUS_LOST, window_id=1),
        sdl3.Event(sdl3.EVENT_WINDOW_FOCUS_GAINED, window_id=2),
    )
    assert edges(state, "a") == (False, True, False)


# Through the real queue, and the stateless shortcuts


def test_events_from_the_queue() -> None:
    state = inp.Input()
    for event in (
        key(sdl3.SCANCODE_SPACE),
        key(sdl3.SCANCODE_SPACE, down=False),
        button(1, x=7, y=8),
        sdl3.Event(sdl3.EVENT_MOUSE_WHEEL, wheel_y=1.0),
    ):
        sdl3.push_event(event)
    for event in sdl3.poll_events():
        state.handle_event(event)
    state.update()
    assert edges(state, "space") == (True, False, True)
    assert state.mouse_pressed("left")
    assert state.mouse_pos == (7.0, 8.0)
    assert state.wheel == (0.0, 1.0)


def test_keys(monkeypatch: pytest.MonkeyPatch) -> None:
    empty = inp.keys()
    assert "a" not in empty
    held = {sdl3.get_key_from_scancode(sdl3.SCANCODE_A, sdl3.KMOD_NONE, True)}
    monkeypatch.setattr(sdl3, "get_keyboard_state", lambda: held)
    keys = inp.keys()
    assert "a" in keys
    assert sdl3.SCANCODE_A in keys
    assert "b" not in keys
    with pytest.raises(ValueError, match="key name"):
        assert "nokey" in keys


def test_mouse_shortcut(monkeypatch: pytest.MonkeyPatch) -> None:
    states = iter([MouseState(0, 10.0, 10.0), MouseState(0b101, 13.0, 8.0)])
    monkeypatch.setattr(inp, "_mouse_state", lambda: next(states))
    monkeypatch.setattr(inp, "_last_pos", None)
    first = inp.mouse()
    assert (first.pos, first.delta, first.left) == ((10.0, 10.0), (0.0, 0.0), False)
    second = inp.mouse()
    assert (second.pos, second.delta) == ((13.0, 8.0), (3.0, -2.0))
    assert (second.left, second.middle, second.right) == (True, False, True)


# Clock


class FakeTime:
    def __init__(self, monkeypatch: pytest.MonkeyPatch) -> None:
        self.now = 5 * SECOND
        self.oversleep = 0
        self.sleeps: list[tuple[str, int]] = []
        monkeypatch.setattr(timer, "ticks_ns", lambda: self.now)
        monkeypatch.setattr(timer, "delay_ns", lambda ns: self._sleep("ns", ns))
        monkeypatch.setattr(timer, "delay_precise", lambda ns: self._sleep("precise", ns))

    def _sleep(self, kind: str, ns: int) -> None:
        assert isinstance(ns, int)
        assert ns > 0
        self.sleeps.append((kind, ns))
        self.now += ns + self.oversleep


@pytest.fixture
def fake(monkeypatch: pytest.MonkeyPatch) -> FakeTime:
    return FakeTime(monkeypatch)


@pytest.mark.parametrize("oversleep", [0, MS])
def test_clock_does_not_drift(fake: FakeTime, oversleep: int) -> None:
    fake.oversleep = oversleep
    clock = timer.Clock(target_fps=60)
    assert clock.tick() == 0.0
    start = fake.now
    for _ in range(3600):
        fake.now += 3 * MS  # work
        clock.tick()
    assert fake.now - start == 60 * SECOND + oversleep
    assert clock.frame_count == 3600
    assert clock.fps == pytest.approx(60, rel=1e-5)
    assert clock.raw_fps == pytest.approx(60, rel=1e-5)


@pytest.mark.parametrize(("precise", "kind"), [(True, "precise"), (False, "ns")])
def test_clock_delay_function(fake: FakeTime, precise: bool, kind: str) -> None:
    clock = timer.Clock(target_fps=100, precise=precise)
    clock.tick()
    assert clock.tick() == 0.01
    assert fake.sleeps == [(kind, 10 * MS)]


def test_clock_slightly_late_catches_up_and_very_late_restarts(fake: FakeTime) -> None:
    clock = timer.Clock(target_fps=100)
    clock.tick()
    fake.now += 15 * MS
    assert clock.tick() == 0.015
    assert clock.tick() == 0.005
    fake.now += SECOND
    assert clock.tick() == 0.25  # clamped
    assert clock.dt == 0.25
    assert clock.raw_fps == pytest.approx(1.0)
    assert clock.tick() == 0.01  # no burst of short frames


def test_clock_without_limit(fake: FakeTime) -> None:
    clock = timer.Clock(max_dt=None)
    assert (clock.fps, clock.raw_fps, clock.dt, clock.frame_count) == (0.0, 0.0, 0.0, 0)
    clock.tick()
    assert clock.tick() == 0.0  # no time passed
    assert clock.raw_fps == 0.0
    fake.now += 2 * SECOND
    assert clock.tick() == 2.0
    assert clock.fps == 0.5
    assert fake.sleeps == []


def test_clock_moving_average(fake: FakeTime) -> None:
    clock = timer.Clock()
    clock.tick()
    for duration in [100 * MS] * 10 + [10 * MS] * 60:
        fake.now += duration
        clock.tick()
    assert clock.fps == 100.0


@pytest.mark.usefixtures("fake")
def test_clock_target_can_change() -> None:
    clock = timer.Clock(target_fps=100)
    clock.tick()
    clock.tick()
    clock.target_fps = 50.0
    assert clock.target_fps == 50.0
    assert clock.tick() == 0.02
    clock.target_fps = None
    assert clock.tick() == 0.0


def test_clock_survives_tick_counter_restart(fake: FakeTime) -> None:
    clock = timer.Clock(target_fps=100)
    clock.tick()
    fake.now = 0  # quit() and init()
    assert clock.tick() == 0.0
    assert fake.sleeps == []
    assert clock.tick() == 0.01


def test_clock_frame(fake: FakeTime) -> None:
    clock = timer.Clock(target_fps=100)
    with clock.frame() as inside:
        assert inside is clock
        assert clock.dt == 0.0
        fake.now += MS
    assert (clock.dt, clock.frame_count) == (0.01, 1)
    with pytest.raises(KeyError), clock.frame():
        raise KeyError
    assert clock.frame_count == 1
    assert len(fake.sleeps) == 1


@pytest.mark.parametrize("bad", [0, -1, float("nan"), float("inf")])
def test_clock_invalid_target(bad: float) -> None:
    with pytest.raises(ValueError, match="target_fps"):
        timer.Clock(target_fps=bad)
    clock = timer.Clock(target_fps=30)
    with pytest.raises(ValueError, match="target_fps"):
        clock.target_fps = bad
    assert clock.target_fps == 30


@pytest.mark.parametrize("bad", [0, -0.5, float("nan")])
def test_clock_invalid_max_dt(bad: float) -> None:
    with pytest.raises(ValueError, match="max_dt"):
        timer.Clock(max_dt=bad)


def test_clock_real_time() -> None:
    assert timer.FPSManager is timer.Clock
    clock = timer.FPSManager(target_fps=100)
    clock.tick()
    start = timer.ticks_ns()
    for _ in range(5):
        clock.tick()
    assert timer.ticks_ns() - start >= 40 * MS
    assert "Clock" in repr(clock)
