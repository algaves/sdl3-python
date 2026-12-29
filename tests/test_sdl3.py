import os

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3


def test_version_and_platform() -> None:
    major, minor, micro = sdl3.get_version()
    assert all(isinstance(v, int) for v in (major, minor, micro))
    assert isinstance(sdl3.get_platform(), str)
    assert isinstance(sdl3.get_error(), str)


def test_init_quit() -> None:
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)
    assert sdl3.was_init(sdl3.INIT_VIDEO) & sdl3.INIT_VIDEO
    sdl3.init_subsystem(sdl3.INIT_EVENTS)
    sdl3.quit_subsystem(sdl3.INIT_EVENTS)
    assert isinstance(sdl3.was_init(), int)
    sdl3.quit()
    assert sdl3.was_init() == 0


def test_window() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    with sdl3.Window("py-sdl3 test", 320, 240, sdl3.WINDOW_HIDDEN) as window:
        assert window.title == "py-sdl3 test"
        assert window.size == (320, 240)
        assert isinstance(window.id, int)
        assert isinstance(window.flags, int)
        px, py = window.position
        assert isinstance(px, int)
        assert isinstance(py, int)
        window.title = "renamed"
        assert window.title == "renamed"
        window.size = (400, 300)
        assert window.size == (400, 300)
        window.hide()
        window.show()


def test_renderer() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("renderer", 160, 120, sdl3.WINDOW_HIDDEN)
    try:
        with sdl3.Renderer(window) as renderer:
            renderer.set_draw_color(255, 0, 0)
            renderer.clear(0, 0, 0)
            renderer.set_draw_color(0, 255, 0, 128)
            renderer.fill_rect(10, 10, 20, 20)
            renderer.draw_rect(0, 0, 40, 40)
            renderer.present()
    finally:
        window.destroy()


def test_events() -> None:
    sdl3.init(sdl3.INIT_EVENTS | sdl3.INIT_VIDEO)
    sdl3.pump_events()
    polled = sdl3.poll_event()
    assert polled is None or isinstance(polled, sdl3.Event)
    waited = sdl3.wait_event(0)
    assert waited is None or isinstance(waited, sdl3.Event)


def test_devices() -> None:
    sdl3.init(sdl3.INIT_AUDIO | sdl3.INIT_JOYSTICK | sdl3.INIT_GAMEPAD)
    assert isinstance(sdl3.get_joysticks(), list)
    assert isinstance(sdl3.get_gamepads(), list)
    with sdl3.AudioDevice() as audio:
        audio.queue(b"\x00" * 64)


def test_renderer_per_window() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("dup", 64, 64, sdl3.WINDOW_HIDDEN)
    try:
        renderer = sdl3.Renderer(window)
        with pytest.raises(sdl3.SdlError):
            sdl3.Renderer(window)
        renderer.destroy()
    finally:
        window.destroy()


def test_quit_invalidates_handles() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("stale", 64, 64, sdl3.WINDOW_HIDDEN)
    sdl3.quit()
    with pytest.raises(ValueError, match="closed"):
        _ = window.size
    del window  # dealloc must not touch SDL after quit()


def test_quit_invalidates_renderer_and_audio() -> None:
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_AUDIO)
    window = sdl3.Window("stale2", 64, 64, sdl3.WINDOW_HIDDEN)
    renderer = sdl3.Renderer(window)
    audio = sdl3.AudioDevice()
    sdl3.quit()
    with pytest.raises(ValueError, match="destroyed"):
        renderer.present()
    with pytest.raises(ValueError, match="closed"):
        audio.queue(b"\x00\x00")
    del renderer, audio, window  # dealloc must not touch SDL after quit()


def test_sdl_error() -> None:
    sdl3.init(sdl3.INIT_JOYSTICK)
    with pytest.raises(sdl3.SdlError):
        sdl3.Joystick(999999)
    assert isinstance(sdl3.get_error(), str)
