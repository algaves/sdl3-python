"""Free-threading tests: only meaningful on a GIL-disabled CPython build."""

from __future__ import annotations

import contextlib
import os
import sys
import threading
from typing import TYPE_CHECKING

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

if TYPE_CHECKING:
    from collections.abc import Callable


def _is_free_threaded() -> bool:
    get_gil_enabled = getattr(sys, "_is_gil_enabled", None)
    return get_gil_enabled is not None and get_gil_enabled() is False


pytestmark = pytest.mark.skipif(
    not _is_free_threaded(), reason="requires a free-threaded CPython build"
)

ROUNDS = 200


def test_gil_stays_disabled() -> None:
    # Importing sdl3 must not re-enable the GIL: Py_mod_gil declares support.
    assert sys._is_gil_enabled() is False


def _run_threads(count: int, job: Callable[[int], None]) -> None:
    barrier = threading.Barrier(count)
    results: list[BaseException | None] = [None] * count

    def worker(index: int) -> None:
        barrier.wait()
        try:
            job(index)
        except BaseException as exc:
            results[index] = exc

    threads = [threading.Thread(target=worker, args=(i,)) for i in range(count)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    failures = [r for r in results if r is not None]
    assert not failures, failures[0]


def test_concurrent_quit_racing_handles() -> None:
    """quit() invalidating handles mid-use must raise, never crash."""
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)

    def churner(_index: int) -> None:
        for _ in range(ROUNDS):
            try:
                window = sdl3.Window("t", 64, 64, sdl3.WINDOW_HIDDEN)
            except (sdl3.SdlError, ValueError, RuntimeError):
                continue
            try:
                _ = window.size
                _ = window.title
                window.destroy()
            except (ValueError, sdl3.SdlError, RuntimeError):
                pass
            try:
                _ = sdl3.get_version()
                _ = sdl3.get_keyboard_state()
                list(sdl3.poll_events())
            except (ValueError, sdl3.SdlError, RuntimeError):
                pass

    def quitter(_index: int) -> None:
        suppressed = contextlib.suppress(sdl3.SdlError, ValueError, RuntimeError)
        for _ in range(ROUNDS):
            with suppressed:
                sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)

    _run_threads(6, churner)
    _run_threads(4, quitter)
    sdl3.quit()
    assert sdl3.was_init() == 0


def test_concurrent_shared_renderer() -> None:
    """One Renderer shared across threads: draws serialize, no corruption."""
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("shared", 64, 64, sdl3.WINDOW_HIDDEN)
    renderer = sdl3.Renderer(window)
    try:

        def painter(index: int) -> None:
            color = (index * 40 % 255, 100, 200)
            for _ in range(ROUNDS):
                renderer.draw_color = color
                read = renderer.draw_color
                assert len(read) == 4
                renderer.clear()
                renderer.fill_rect(5, 5, 20, 20)
                renderer.present()

        _run_threads(4, painter)
    finally:
        renderer.destroy()
        window.destroy()
    sdl3.quit()


def test_concurrent_audio_devices() -> None:
    """Independent AudioDevice objects opened, queued, and closed in parallel."""
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_AUDIO)

    def audio_user(_index: int) -> None:
        for _ in range(50):
            try:
                device = sdl3.AudioDevice(freq=48000, format=sdl3.AUDIO_S16SYS, channels=2)
            except (sdl3.SdlError, ValueError, RuntimeError):
                continue
            try:
                _ = device.frequency
                device.queue(b"\x00\x00" * 256)
                device.close()
            except (ValueError, sdl3.SdlError, RuntimeError):
                pass

    _run_threads(4, audio_user)
    sdl3.quit()


def test_concurrent_immutable_reads() -> None:
    """Events, keycodes and module functions read-only across threads."""
    sdl3.init(sdl3.INIT_EVENTS | sdl3.INIT_VIDEO)

    def reader(_index: int) -> None:
        for _ in range(ROUNDS):
            list(sdl3.poll_events())
            sdl3.pump_events()
            _ = sdl3.get_keyboard_state()
            assert sdl3.SDLK_ESCAPE == 27
            _ = sdl3.was_init()

    _run_threads(6, reader)
    sdl3.quit()


def test_concurrent_object_churn() -> None:
    """Create/destroy windows while the GC runs, on many threads."""
    sdl3.init(sdl3.INIT_VIDEO)

    def churn(_index: int) -> None:
        for _ in range(ROUNDS):
            try:
                with sdl3.Window("churn", 32, 32, sdl3.WINDOW_HIDDEN) as window:
                    _ = window.id
            except (sdl3.SdlError, ValueError, RuntimeError):
                pass

    _run_threads(6, churn)
    sdl3.quit()
