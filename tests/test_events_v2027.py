"""Event payloads, queue functions, filters and watchers."""

from __future__ import annotations

import os
import subprocess
import sys
import threading
import time
import weakref
from typing import TYPE_CHECKING, Any, Callable

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import app

if TYPE_CHECKING:
    from collections.abc import Iterator

USER = sdl3.EVENT_USER


@pytest.fixture
def events() -> Iterator[None]:
    sdl3.init(sdl3.INIT_EVENTS)
    sdl3.flush_events()
    try:
        yield
    finally:
        sdl3.quit()


def user(code: int) -> sdl3.Event:
    return sdl3.Event(USER, code=code)


def codes() -> list[int]:
    return [e.code for e in sdl3.poll_events() if e.type == USER]


def run_isolated(code: str) -> str:
    """Run code in a child process, so that a deadlock fails instead of hanging."""
    prelude = "import sdl3, threading, time\nsdl3.init()\n"
    result = subprocess.run(
        [sys.executable, "-c", prelude + code],
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )
    assert result.returncode == 0, result.stderr
    return result.stdout


# Payloads


PAYLOADS: list[tuple[int, dict[str, Any]]] = [
    (sdl3.EVENT_WINDOW_RESIZED, {"window_id": 3, "data1": 640, "data2": -1}),
    (sdl3.EVENT_KEY_DOWN, {"window_id": 1, "key": 97, "scancode": 4, "mod": 1, "down": True}),
    (sdl3.EVENT_MOUSE_MOTION, {"x": 5, "y": -6, "state": 1, "which": 2}),
    (sdl3.EVENT_MOUSE_BUTTON_UP, {"button": 1, "clicks": 2, "down": False}),
    (
        sdl3.EVENT_MOUSE_WHEEL,
        {
            "wheel_x": 0.25,
            "wheel_y": -1.5,
            "direction": sdl3.MOUSEWHEEL_FLIPPED,
            "mouse_x": 10.5,
            "mouse_y": 11.5,
            "which": 7,
            "window_id": 9,
        },
    ),
    (sdl3.EVENT_TEXT_INPUT, {"text": "h\u00e9llo \U0001f600", "window_id": 1}),
    (sdl3.EVENT_TEXT_EDITING, {"text": "\u306b", "start": 0, "length": 1}),
    (sdl3.EVENT_DROP_FILE, {"text": "/tmp/a\udcff", "source": "fm", "drop_x": 1.5, "drop_y": 2.5}),
    (sdl3.EVENT_DROP_TEXT, {"text": "dropped"}),
    (
        sdl3.EVENT_FINGER_MOTION,
        {
            "touch_id": 2**64 - 1,
            "finger_id": 2**63,
            "touch_x": 0.5,
            "touch_y": 0.25,
            "touch_dx": -0.125,
            "touch_dy": 0.125,
            "pressure": 0.75,
            "window_id": 4,
        },
    ),
    (sdl3.EVENT_PINCH_UPDATE, {"scale": 1.5, "window_id": 4}),
    (sdl3.EVENT_PEN_PROXIMITY_IN, {"which": 5, "window_id": 4}),
    (sdl3.EVENT_PEN_DOWN, {"pen_x": 1.5, "pen_y": 2.5, "eraser": True, "pen_state": 1}),
    (sdl3.EVENT_PEN_BUTTON_DOWN, {"button": 2, "pen_x": 1.5, "which": 5}),
    (sdl3.EVENT_PEN_MOTION, {"pen_x": 0.5, "pen_y": 0.25}),
    (sdl3.EVENT_PEN_AXIS, {"axis": 1, "pen_value": -12.5, "pen_x": 3.5}),
    (USER, {"code": -5, "window_id": 2}),
]


@pytest.mark.usefixtures("events")
@pytest.mark.parametrize(("event_type", "fields"), PAYLOADS)
def test_payload_survives_the_queue(event_type: int, fields: dict[str, Any]) -> None:
    assert sdl3.push_event(sdl3.Event(event_type, **fields)) is True
    peeked = sdl3.peek_events(event_type, event_type)
    polled = [e for e in sdl3.poll_events() if e.type == event_type]
    assert len(peeked) == len(polled) == 1
    sdl3.quit()  # Event objects do not depend on SDL's memory
    for event in (peeked[0], polled[0]):
        # Ticks start at SDL's first call, and the browser clock is coarse.
        assert event.timestamp > 0 or sys.platform == "emscripten"
        for name, value in fields.items():
            assert getattr(event, name) == value
            assert type(getattr(event, name)) is type(value)


def test_event_defaults() -> None:
    event = sdl3.Event()
    assert event.type == 0
    assert event.data == ()
    assert event.text == event.source == ""
    assert event.wheel_x == 0.0
    assert isinstance(event.wheel_x, float)
    assert event.down is False
    assert event.touch_id == 0
    assert sdl3.Event(type=sdl3.EVENT_KEY_DOWN).down is True
    assert sdl3.Event(sdl3.EVENT_KEY_UP).down is False
    assert sdl3.Event(sdl3.EVENT_TEXT_EDITING).start == -1
    assert sdl3.Event(sdl3.EVENT_MOUSE_MOTION, x=3.75).x == 3
    assert sdl3.Event(sdl3.EVENT_MOUSE_MOTION, x=float("inf")).x == 0
    with pytest.raises(AttributeError):
        event.type = 3  # type: ignore[misc]


@pytest.mark.parametrize(
    ("args", "kwargs", "error"),
    [
        ((-1,), {}, OverflowError),
        ((0x10000,), {}, OverflowError),
        (("x",), {}, TypeError),
        ((1, 2), {}, TypeError),
        ((USER,), {"type": USER}, TypeError),
        ((USER,), {"bogus": 1}, TypeError),
        ((USER,), {"text": "x"}, TypeError),
        ((USER,), {"code": 2**31}, OverflowError),
        ((sdl3.EVENT_MOUSE_BUTTON_DOWN,), {"button": 256}, OverflowError),
        ((sdl3.EVENT_FINGER_DOWN,), {"touch_id": 2**64}, OverflowError),
        ((sdl3.EVENT_FINGER_DOWN,), {"touch_id": -1}, OverflowError),
        ((sdl3.EVENT_MOUSE_WHEEL,), {"wheel_x": "1"}, TypeError),
        ((sdl3.EVENT_TEXT_INPUT,), {"text": b"x"}, TypeError),
        ((sdl3.EVENT_TEXT_INPUT,), {"text": "a\0b"}, ValueError),
    ],
)
def test_event_rejects_bad_arguments(
    args: tuple[Any, ...], kwargs: dict[str, Any], error: type[Exception]
) -> None:
    with pytest.raises(error):
        sdl3.Event(*args, **kwargs)


def test_window_events() -> None:
    sdl3.init()
    try:
        seen: list[tuple[int, int, int]] = []
        sdl3.add_event_watch(lambda e: seen.append((e.type, e.data1, e.data2)))
        with sdl3.Window("events", 100, 100) as window:
            window.size = (320, 200)
            resized = [e for e in sdl3.poll_events() if e.type == sdl3.EVENT_WINDOW_RESIZED]
            assert [(e.data1, e.data2) for e in resized] == [(320, 200)]
            assert resized[0].window_id > 0
            assert (sdl3.EVENT_WINDOW_RESIZED, 320, 200) in seen
    finally:
        sdl3.quit()


# Queue


@pytest.mark.usefixtures("events")
def test_queue_functions() -> None:
    for code in range(4):
        sdl3.push_event(user(code))
    sdl3.push_event(sdl3.Event(USER + 1))
    assert sdl3.has_event(USER)
    assert not sdl3.has_event(USER + 2)
    assert [e.code for e in sdl3.peek_events(USER, USER)] == [0, 1, 2, 3]
    assert [e.code for e in sdl3.peek_events(USER, USER, max_events=2)] == [0, 1]
    assert sdl3.peek_events(max_events=0) == []
    assert len(sdl3.peek_events(USER)) == 5
    sdl3.flush_event(USER + 1)
    assert not sdl3.has_event(USER + 1)
    assert codes() == [0, 1, 2, 3]
    sdl3.push_event(user(9))
    sdl3.flush_events(USER, USER + 5)
    assert sdl3.peek_events(USER) == []
    for bad in (-1, 0x10000):
        with pytest.raises(OverflowError):
            sdl3.has_event(bad)
        with pytest.raises(OverflowError):
            sdl3.flush_event(bad)


@pytest.mark.usefixtures("events")
def test_push_rejects_invalid_events() -> None:
    with pytest.raises(TypeError):
        sdl3.push_event(USER)  # type: ignore[arg-type]
    for bad in (0, *range(0x101, 0x107), 0x201, 0x7F00):
        with pytest.raises(ValueError, match="cannot be pushed"):
            sdl3.push_event(sdl3.Event(bad))


def test_queue_without_init() -> None:
    sdl3.quit()
    with pytest.raises(sdl3.SdlError, match="not initialized"):
        sdl3.push_event(user(1))
    with pytest.raises(sdl3.SdlError, match="not initialized"):
        sdl3.add_event_watch(print)
    with pytest.raises(sdl3.SdlError, match="not initialized"):
        sdl3.set_event_filter(bool)
    sdl3.set_event_filter(None)
    assert sdl3.remove_event_watch(print) is False
    assert sdl3.peek_events() == []
    assert not sdl3.has_event(USER)
    sdl3.flush_events()
    assert sdl3.wait_event(-1) is None


@pytest.mark.usefixtures("events")
def test_pushed_strings_outlive_many_flushes_and_repushes() -> None:
    kept = sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="kept")
    sdl3.push_event(kept)
    for i in range(500):
        sdl3.push_event(sdl3.Event(sdl3.EVENT_DROP_TEXT, text=f"text {i}", source="s" * i))
        if i % 100 == 99:
            sdl3.flush_event(sdl3.EVENT_DROP_TEXT)
    for i in range(300):
        sdl3.push_event(sdl3.Event(sdl3.EVENT_DROP_FILE, text=f"file {i}"))
    event = sdl3.poll_event()
    while event is not None and event.type != sdl3.EVENT_TEXT_INPUT:
        event = sdl3.poll_event()
    assert event is not None
    assert event.text == "kept"
    assert [e.text for e in sdl3.peek_events(sdl3.EVENT_DROP_FILE, sdl3.EVENT_DROP_FILE)] == [
        f"file {i}" for i in range(300)
    ]
    sdl3.flush_events()
    sdl3.push_event(event)
    assert [e.text for e in sdl3.poll_events() if e.type == sdl3.EVENT_TEXT_INPUT] == ["kept"]


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
@pytest.mark.usefixtures("events")
def test_wait_event_is_woken_by_another_thread() -> None:
    def push_later() -> None:
        time.sleep(0.1)
        sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="wake"))

    thread = threading.Thread(target=push_later)
    thread.start()
    event = sdl3.wait_event(10_000)
    while event is not None and event.type != sdl3.EVENT_TEXT_INPUT:
        event = sdl3.wait_event(10_000)
    thread.join()
    assert event is not None
    assert event.text == "wake"


@pytest.mark.usefixtures("events")
def test_wait_event_times_out() -> None:
    sdl3.flush_events()
    start = time.monotonic()
    while sdl3.wait_event(120) is not None:
        start = time.monotonic()
    assert 0.1 < time.monotonic() - start < 5


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
def test_quit_ends_a_wait_in_another_thread() -> None:
    out = run_isolated(
        """
results = []
def wait():
    while True:
        event = sdl3.wait_event()
        if event is None:
            break
    results.append("done")
t = threading.Thread(target=wait)
t.start()
time.sleep(0.2)
sdl3.quit()
t.join(10)
print(results)
"""
    )
    assert out.strip() == "['done']"


# Filter and watchers


@pytest.mark.usefixtures("events")
def test_watchers_run_in_order_before_push_returns() -> None:
    log: list[tuple[str, int]] = []
    sdl3.add_event_watch(lambda e: log.append(("a", e.code)))
    sdl3.add_event_watch(lambda e: log.append(("b", e.code)))
    assert sdl3.push_event(user(1))
    assert log == [("a", 1), ("b", 1)]
    assert codes() == [1]
    assert log == [("a", 1), ("b", 1)]


@pytest.mark.usefixtures("events")
def test_filter_drops_events_before_queue_and_watchers() -> None:
    watched: list[int] = []
    sdl3.add_event_watch(lambda e: watched.append(e.code))
    sdl3.push_event(user(1))
    sdl3.push_event(user(2))
    calls: list[int] = []

    def only_even(event: sdl3.Event) -> bool:
        calls.append(event.code)
        return event.code % 2 == 0

    sdl3.set_event_filter(only_even)  # also applies to events already queued
    assert calls == [1, 2]
    assert [e.code for e in sdl3.peek_events(USER, USER)] == [2]
    assert sdl3.push_event(user(3)) is False
    assert sdl3.push_event(user(4)) is True
    assert calls == [1, 2, 3, 4]
    assert watched == [1, 2, 4]
    assert codes() == [2, 4]
    sdl3.set_event_filter(None)
    assert sdl3.push_event(user(5)) is True
    assert calls == [1, 2, 3, 4]


@pytest.mark.usefixtures("events")
def test_watcher_can_call_sdl3() -> None:
    log: list[object] = []

    def watch(event: sdl3.Event) -> None:
        log.append(sdl3.get_mod_state())
        log.append(sdl3.has_event(USER))
        if event.code == 1:
            assert sdl3.push_event(user(2))
        sdl3.pump_events()
        log.append(event.code)

    sdl3.add_event_watch(watch)
    sdl3.push_event(user(1))
    assert log == [0, True, 1]  # the nested push is delivered by the next call
    sdl3.pump_events()
    assert log[3:] == [0, True, 2]


@pytest.mark.usefixtures("events")
def test_filter_can_poll_and_wait() -> None:
    nested: list[object] = []

    def check(event: sdl3.Event) -> bool:
        nested.append(sdl3.poll_event())
        nested.append(sdl3.wait_event(5))
        return event.code != 1

    sdl3.flush_events()
    sdl3.set_event_filter(check)
    assert sdl3.push_event(user(1)) is False
    assert sdl3.push_event(user(2)) is True
    assert nested == [None] * 4  # undecided events stay hidden
    assert codes() == [2]


@pytest.mark.usefixtures("events")
def test_remove_and_replace_from_inside_callbacks() -> None:
    log: list[str] = []

    def second(_: sdl3.Event) -> None:
        log.append("second")

    def first(_: sdl3.Event) -> None:
        log.append("first")
        assert sdl3.remove_event_watch(first)
        assert sdl3.remove_event_watch(second)
        sdl3.add_event_watch(third)

    def third(_: sdl3.Event) -> None:
        log.append("third")

    sdl3.add_event_watch(first)
    sdl3.add_event_watch(second)
    sdl3.push_event(user(1))
    assert log == ["first"]
    sdl3.push_event(user(2))
    assert log == ["first", "third"]
    assert sdl3.remove_event_watch(first) is False

    def filter_once(_: sdl3.Event) -> bool:
        sdl3.set_event_filter(None)
        return False

    sdl3.set_event_filter(filter_once)
    sdl3.flush_events()
    sdl3.set_event_filter(filter_once)
    assert sdl3.push_event(user(3)) is False
    assert sdl3.push_event(user(4)) is True
    assert codes() == [4]


class Counter:
    def __init__(self) -> None:
        self.count = 0

    def watch(self, _: sdl3.Event) -> None:
        self.count += 1


@pytest.mark.usefixtures("events")
def test_bound_methods_and_lifetime() -> None:
    counter = Counter()
    ref = weakref.ref(counter)
    sdl3.add_event_watch(counter.watch)
    sdl3.push_event(user(1))
    assert counter.count == 1
    del counter
    live = ref()
    assert live is not None  # kept alive by the registration
    assert sdl3.remove_event_watch(live.watch) is True
    del live
    assert ref() is None

    other = Counter()
    ref = weakref.ref(other)
    sdl3.add_event_watch(other.watch)
    del other
    sdl3.quit()
    assert ref() is None


@pytest.mark.usefixtures("events")
def test_callback_exceptions_are_unraisable(monkeypatch: pytest.MonkeyPatch) -> None:
    unraisable: list[Any] = []
    monkeypatch.setattr(sys, "unraisablehook", lambda args: unraisable.append(args.exc_value))
    log: list[int] = []

    def bad(_: sdl3.Event) -> bool:
        raise ValueError("boom")

    sdl3.add_event_watch(bad)
    sdl3.add_event_watch(lambda e: log.append(e.code))
    sdl3.set_event_filter(bad)
    unraisable.clear()
    assert sdl3.push_event(user(7)) is True
    assert log == [7]
    assert [str(e) for e in unraisable] == ["boom", "boom"]


def test_hooks_reject_non_callables() -> None:
    with pytest.raises(TypeError):
        sdl3.set_event_filter(3)  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        sdl3.add_event_watch(None)  # type: ignore[arg-type]


@pytest.mark.parametrize(
    "shutdown",
    [sdl3.quit, lambda: sdl3.quit_subsystem(sdl3.INIT_EVENTS)],
    ids=["quit", "subsystem"],
)
def test_shutdown_removes_hooks(shutdown: Callable[[], None]) -> None:
    sdl3.quit()
    log: list[int] = []

    def watch(event: sdl3.Event) -> None:
        log.append(event.code)

    sdl3.init(sdl3.INIT_EVENTS)
    sdl3.add_event_watch(watch)
    sdl3.set_event_filter(lambda _: False)
    shutdown()
    sdl3.init(sdl3.INIT_EVENTS)
    try:
        assert sdl3.push_event(user(1)) is True
        assert log == []
        sdl3.add_event_watch(watch)
        sdl3.push_event(user(2))
        assert log == [2]
    finally:
        sdl3.quit()


@pytest.mark.usefixtures("events")
def test_quit_inside_a_callback() -> None:
    log: list[str] = []

    def stop(_: sdl3.Event) -> None:
        log.append("stop")
        sdl3.quit()

    sdl3.add_event_watch(stop)
    sdl3.add_event_watch(lambda _: log.append("unreachable"))
    sdl3.push_event(user(1))
    assert log == ["stop"]
    assert sdl3.poll_event() is None


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
def test_pushing_from_threads_while_watching() -> None:
    out = run_isolated(
        """
seen = []
def watch(event):
    if event.type == sdl3.EVENT_TEXT_INPUT:
        sdl3.get_mod_state()
        sdl3.has_event(event.type)
        seen.append(event.text)
sdl3.add_event_watch(watch)
sdl3.set_event_filter(lambda e: not e.text.endswith("7"))
N = 200
def push(n):
    for i in range(N):
        sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text=f"{n}-{i}"))
threads = [threading.Thread(target=push, args=(n,)) for n in range(4)]
for t in threads: t.start()
polled = []
while any(t.is_alive() for t in threads):
    polled += [e.text for e in sdl3.poll_events() if e.type == sdl3.EVENT_TEXT_INPUT]
    e = sdl3.wait_event(1)
    if e is not None and e.type == sdl3.EVENT_TEXT_INPUT: polled.append(e.text)
for t in threads: t.join()
polled += [e.text for e in sdl3.poll_events() if e.type == sdl3.EVENT_TEXT_INPUT]
expected = sorted(f"{n}-{i}" for n in range(4) for i in range(N) if i % 10 != 7)
assert sorted(polled) == expected, (len(polled), len(expected))
assert sorted(seen) == expected, (len(seen), len(expected))
print("ok")
"""
    )
    assert out.strip() == "ok"


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no processes")
def test_exit_with_hooks_installed() -> None:
    out = run_isolated(
        """
sdl3.add_event_watch(lambda e: None)
sdl3.set_event_filter(lambda e: True)
sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="left in the queue"))
threading.Thread(target=sdl3.wait_event, daemon=True).start()
print("bye")
"""
    )
    assert out.strip() == "bye"


# app.run


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_events_are_filtered_watched_and_keep_their_text() -> None:
    texts: list[str] = []
    watched: list[str] = []

    def on_init(_: list[str]) -> app.AppResult:
        sdl3.init(sdl3.INIT_EVENTS)
        sdl3.set_event_filter(lambda e: e.text != "drop me")
        sdl3.add_event_watch(lambda e: watched.append(e.text) if e.text else None)
        for text in ("one", "drop me", "two", "three"):
            sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text=text))
        return app.AppResult.CONTINUE

    def on_event(event: sdl3.Event) -> app.AppResult:
        if event.type == sdl3.EVENT_TEXT_INPUT:
            sdl3.pump_events()
            sdl3.flush_events(USER)
            texts.append(event.text)
        return app.AppResult.CONTINUE

    app.run(init=on_init, iterate=lambda: app.AppResult.SUCCESS, event=on_event)
    assert texts == watched == ["one", "two", "three"]
    sdl3.init(sdl3.INIT_EVENTS)
    try:
        assert sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="drop me")) is True
        assert watched == ["one", "two", "three"]
    finally:
        sdl3.quit()


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_survives_quit_inside_on_event() -> None:
    texts: list[str] = []

    def on_init(_: list[str]) -> app.AppResult:
        sdl3.init(sdl3.INIT_EVENTS)
        for text in ("one", "two"):
            sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text=text))
        return app.AppResult.CONTINUE

    def on_event(event: sdl3.Event) -> app.AppResult:
        if event.text:
            texts.append(event.text)
            sdl3.quit()
        return app.AppResult.CONTINUE

    app.run(init=on_init, iterate=lambda: app.AppResult.SUCCESS, event=on_event)
    assert texts == ["one"]


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_events_survive_reinit_outside_on_event() -> None:
    texts: list[str] = []

    def on_init(_: list[str]) -> app.AppResult:
        sdl3.init(sdl3.INIT_EVENTS)
        sdl3.quit()
        sdl3.init(sdl3.INIT_EVENTS)
        sdl3.push_event(sdl3.Event(sdl3.EVENT_TEXT_INPUT, text="fresh"))
        return app.AppResult.CONTINUE

    def on_event(event: sdl3.Event) -> app.AppResult:
        if event.text:
            texts.append(event.text)
        return app.AppResult.CONTINUE

    app.run(init=on_init, iterate=lambda: app.AppResult.SUCCESS, event=on_event)
    assert texts == ["fresh"]


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_lifecycle_push_does_not_deadlock() -> None:
    out = run_isolated(
        """
from sdl3 import app
def iterate():
    try:
        sdl3.push_event(sdl3.Event(0x101))
    except ValueError:
        print("rejected")
    return app.AppResult.SUCCESS
app.run(iterate=iterate, event=lambda e: app.AppResult.CONTINUE)
"""
    )
    assert out.strip() == "rejected"
