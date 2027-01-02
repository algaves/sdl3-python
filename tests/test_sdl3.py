import importlib
import os
import sys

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
    with sdl3.Window("sdl3-python test", 320, 240, sdl3.WINDOW_HIDDEN) as window:
        assert window.title == "sdl3-python test"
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
        window.position = (10, 20)
        sdl3.pump_events()
        assert window.position == (10, 20)
        window.hide()
        window.show()


def test_renderer() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("renderer", 160, 120, sdl3.WINDOW_HIDDEN)
    try:
        with sdl3.Renderer(window) as renderer:
            renderer.draw_color = (255, 0, 0)
            assert renderer.draw_color == (255, 0, 0, 255)
            renderer.draw_color = (0, 255, 0, 128)
            assert renderer.draw_color == (0, 255, 0, 128)
            renderer.clear()
            renderer.fill_rect(10, 10, 20, 20)
            renderer.draw_rect(0, 0, 40, 40)
            renderer.present()
    finally:
        window.destroy()


def test_renderer_clear_with_color() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("clear", 64, 64, sdl3.WINDOW_HIDDEN)
    try:
        renderer = sdl3.Renderer(window)
        try:
            renderer.clear(0, 0, 0)
            assert renderer.draw_color == (0, 0, 0, 255)
            renderer.clear(10, 20, 30, 40)
            assert renderer.draw_color == (10, 20, 30, 40)
        finally:
            renderer.destroy()
    finally:
        window.destroy()


def test_renderer_draw_color_validation() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("colors", 64, 64, sdl3.WINDOW_HIDDEN)
    try:
        with sdl3.Renderer(window) as renderer:
            with pytest.raises(ValueError, match=r"range 0\.\.255"):
                renderer.draw_color = (256, 0, 0)
            with pytest.raises(ValueError, match=r"range 0\.\.255"):
                renderer.draw_color = (-1, 0, 0)
            with pytest.raises(ValueError, match="draw_color must have"):
                renderer.draw_color = (0, 0)
            with pytest.raises(ValueError, match="draw_color must have"):
                renderer.draw_color = (1, 2, 3, 4, 5)
            with pytest.raises(TypeError):
                renderer.draw_color = "red"
    finally:
        window.destroy()


def test_poll_event() -> None:
    sdl3.init(sdl3.INIT_EVENTS | sdl3.INIT_VIDEO)
    sdl3.pump_events()
    polled = sdl3.poll_event()
    assert polled is None or isinstance(polled, sdl3.Event)
    waited = sdl3.wait_event(0)
    assert waited is None or isinstance(waited, sdl3.Event)


def test_poll_events_iterator() -> None:
    sdl3.init(sdl3.INIT_EVENTS | sdl3.INIT_VIDEO)
    sdl3.pump_events()
    events = list(sdl3.poll_events())
    assert all(isinstance(event, sdl3.Event) for event in events)
    # Draining the queue leaves it empty: iterating again stops immediately.
    assert list(sdl3.poll_events()) == []


def test_get_keyboard_state() -> None:
    sdl3.init(sdl3.INIT_EVENTS | sdl3.INIT_VIDEO)
    sdl3.pump_events()
    keys = sdl3.get_keyboard_state()
    assert isinstance(keys, set)
    assert all(isinstance(key, int) for key in keys)
    # The dummy video driver never reports pressed keys.
    assert sdl3.K_ESCAPE not in keys


def test_devices() -> None:
    sdl3.init(sdl3.INIT_AUDIO | sdl3.INIT_JOYSTICK | sdl3.INIT_GAMEPAD)
    assert isinstance(sdl3.get_joysticks(), list)
    assert isinstance(sdl3.get_gamepads(), list)
    with sdl3.AudioDevice() as audio:
        audio.queue(b"\x00" * 64)
        assert isinstance(audio.frequency, int)
        assert audio.frequency > 0
        assert audio.format == sdl3.AUDIO_S16SYS
        assert audio.channels >= 1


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
    with pytest.raises(ValueError, match="closed"):
        window.position = (0, 0)
    del window  # dealloc must not touch SDL after quit()


def test_quit_invalidates_renderer_and_audio() -> None:
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_AUDIO)
    window = sdl3.Window("stale2", 64, 64, sdl3.WINDOW_HIDDEN)
    renderer = sdl3.Renderer(window)
    audio = sdl3.AudioDevice()
    sdl3.quit()
    with pytest.raises(ValueError, match="destroyed"):
        renderer.present()
    with pytest.raises(ValueError, match="destroyed"):
        _ = renderer.draw_color
    with pytest.raises(ValueError, match="destroyed"):
        renderer.draw_color = (0, 0, 0)
    with pytest.raises(ValueError, match="closed"):
        _ = audio.frequency
    with pytest.raises(ValueError, match="closed"):
        audio.queue(b"\x00\x00")
    del renderer, audio, window  # dealloc must not touch SDL after quit()


def test_sdl_error() -> None:
    sdl3.init(sdl3.INIT_JOYSTICK)
    with pytest.raises(sdl3.SdlError):
        sdl3.Joystick(999999)
    assert isinstance(sdl3.get_error(), str)


def test_key_constants() -> None:
    assert sdl3.K_ESCAPE == 27
    assert sdl3.K_RETURN == 13
    assert sdl3.K_SPACE == 32
    assert sdl3.K_A == 97  # letter keys use uppercase names
    assert sdl3.K_F1 == 0x4000003A
    assert sum(1 for name in dir(sdl3) if name.startswith("K_")) >= 250


def test_private_extension_module_hidden() -> None:
    assert hasattr(sdl3, "__path__")
    assert not hasattr(sdl3, "_sdl3")
    assert "sdl3._sdl3" not in sys.modules
    with pytest.raises(ModuleNotFoundError):
        importlib.import_module("sdl3._sdl3")


def test_all_is_sorted_public_names() -> None:
    assert sdl3.__all__ == sorted(sdl3.__all__)
    assert all(not name.startswith("_") for name in sdl3.__all__)
    assert {"Window", "Renderer", "Surface", "Texture", "Event"} <= set(sdl3.__all__)


@pytest.mark.skipif(
    sys.platform == "emscripten", reason="the Emscripten build has no SDL3_ttf or SDL3_net"
)
def test_satellites_exposed_via_submodules() -> None:
    for name, backing in (
        ("image", ("image_load", "image_load_texture", "image_save_png")),
        ("ttf", ("Font", "TTF_STYLE_BOLD")),
        ("mixer", ("Mixer", "Audio", "Track")),
        (
            "net",
            (
                "Address",
                "Server",
                "Stream",
                "DatagramSocket",
                "resolve_hostname",
                "connect",
            ),
        ),
        ("gpu", ("Device", "Shader", "get_driver", "get_num_drivers")),
        (
            "sensor",
            (
                "Sensor",
                "sensor_get_ids",
                "sensor_update",
                "SENSOR_ACCEL",
                "STANDARD_GRAVITY",
            ),
        ),
        ("app", ("app_run", "APP_CONTINUE", "APP_SUCCESS", "APP_FAILURE")),
    ):
        module = importlib.import_module(f"sdl3.{name}")
        assert getattr(sdl3, name) is module
        assert module.__name__ == f"sdl3.{name}"
        for attr in backing:
            assert not hasattr(sdl3, attr), attr
