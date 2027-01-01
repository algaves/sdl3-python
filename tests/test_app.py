from __future__ import annotations

import os
import sys

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import app


def test_app_result_enum() -> None:
    assert app.AppResult.CONTINUE == 0
    assert app.AppResult.SUCCESS == 1
    assert app.AppResult.FAILURE == 2


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_run_callbacks_lifecycle() -> None:
    events: list[str] = []
    quit_results: list[app.AppResult] = []
    ticks = 0

    def on_init(argv: list[str]) -> app.AppResult:
        events.append("init")
        assert argv == ["demo", "--flag"]
        return app.AppResult.CONTINUE

    def on_iterate() -> app.AppResult:
        nonlocal ticks
        events.append("iterate")
        ticks += 1
        return app.AppResult.SUCCESS if ticks >= 2 else app.AppResult.CONTINUE

    def on_quit(result: app.AppResult) -> None:
        events.append("quit")
        quit_results.append(result)

    result = app.run(init=on_init, iterate=on_iterate, quit=on_quit, argv=["demo", "--flag"])
    assert result == app.AppResult.SUCCESS
    assert events == ["init", "iterate", "iterate", "quit"]
    assert quit_results == [app.AppResult.SUCCESS]


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_subclass() -> None:
    log: list[str] = []

    class DemoApp(app.App):
        def on_init(self, argv: list[str]) -> app.AppResult:
            log.append(f"init:{len(argv)}")
            return app.AppResult.CONTINUE

        def on_iterate(self) -> app.AppResult:
            log.append("iterate")
            return app.AppResult.SUCCESS

        def on_quit(self, result: app.AppResult) -> None:
            log.append(f"quit:{result.name}")

    res = DemoApp().run(argv=["prog"])
    assert res == app.AppResult.SUCCESS
    assert log == ["init:1", "iterate", "quit:SUCCESS"]


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_exception_propagation() -> None:
    quit_seen: list[app.AppResult] = []

    def bad_iterate() -> app.AppResult:
        raise RuntimeError("boom inside callback")

    def on_quit(result: app.AppResult) -> None:
        quit_seen.append(result)

    with pytest.raises(RuntimeError, match="boom inside callback"):
        app.run(iterate=bad_iterate, quit=on_quit, argv=["prog"])
    assert quit_seen == [app.AppResult.FAILURE]


def test_event_data_default_empty() -> None:
    sdl3.init(sdl3.INIT_EVENTS | sdl3.INIT_VIDEO)
    try:
        sdl3.pump_events()
        ev = sdl3.poll_event()
        if ev is not None and ev.type != sdl3.EVENT_SENSOR_UPDATE:
            assert ev.data == ()
    finally:
        sdl3.quit()


@pytest.mark.skipif(sys.platform != "emscripten", reason="Emscripten only")
def test_app_run_is_rejected_on_emscripten() -> None:
    called: list[str] = []
    with pytest.raises(NotImplementedError, match="Emscripten"):
        app.run(iterate=lambda: called.append("iterate") or app.AppResult.SUCCESS)
    assert called == []
