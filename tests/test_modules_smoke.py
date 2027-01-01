"""Portable module-by-module smoke tests for sdl3-python.

Runs under headless drivers (SDL_VIDEODRIVER=dummy, SDL_AUDIODRIVER=dummy) in
both Linux CI (`tests.yml`) and repaired Windows wheels (`publish.yml`).
"""

from __future__ import annotations

import asyncio
import os
import socket
import sys
import tempfile
from pathlib import Path
from typing import Any

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "examples" / "assets"
TONE = ASSETS / "audio" / "tone.wav"
FONT = ASSETS / "fonts" / "NotoSans-Regular.ttf"


def _import_optional(name: str) -> Any:
    try:
        return __import__(f"sdl3.{name}", fromlist=[name])
    except ImportError as exc:
        pytest.skip(f"sdl3.{name} not built: {exc}")


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def test_core_module() -> None:
    major, minor, micro = sdl3.get_version()
    assert all(isinstance(part, int) for part in (major, minor, micro))
    assert major == 3
    assert isinstance(sdl3.get_platform(), str)
    assert isinstance(sdl3.get_error(), str)
    assert issubclass(sdl3.SdlError, RuntimeError)
    assert sdl3.K_ESCAPE == 27
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)
    try:
        assert sdl3.was_init(sdl3.INIT_VIDEO) & sdl3.INIT_VIDEO
    finally:
        sdl3.quit()
    assert sdl3.was_init() == 0


def test_video_and_render_modules() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("smoke", 160, 120, sdl3.WINDOW_HIDDEN)
    try:
        assert window.title == "smoke"
        assert window.size == (160, 120)
        renderer = sdl3.Renderer(window)
        try:
            renderer.clear(10, 20, 30, 255)
            assert renderer.draw_color == (10, 20, 30, 255)
            renderer.fill_rect(4, 4, 16, 16)
            renderer.present()
        finally:
            renderer.destroy()
    finally:
        window.close()
        sdl3.quit()


def test_events_and_keyboard_modules() -> None:
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)
    try:
        sdl3.pump_events()
        assert isinstance(list(sdl3.poll_events()), list)
        polled = sdl3.poll_event()
        assert polled is None or isinstance(polled, sdl3.Event)
        waited = sdl3.wait_event(timeout_ms=0)
        assert waited is None or isinstance(waited, sdl3.Event)
        keys = sdl3.get_keyboard_state()
        assert isinstance(keys, set)
    finally:
        sdl3.quit()


def test_audio_and_joystick_modules() -> None:
    sdl3.init(sdl3.INIT_AUDIO | sdl3.INIT_JOYSTICK | sdl3.INIT_GAMEPAD)
    try:
        assert isinstance(sdl3.get_joysticks(), list)
        assert isinstance(sdl3.get_gamepads(), list)
        with sdl3.AudioDevice() as audio:
            assert audio.frequency > 0
            assert audio.channels >= 1
            audio.queue(b"\x00" * 32)
    finally:
        sdl3.quit()


def test_iostream_module() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "smoke.bin"
        payload = b"sdl3-python smoke"
        with sdl3.IOStream.from_file(path, "wb") as out:
            assert out.write(payload) == len(payload)
            out.flush()
        with sdl3.IOStream.from_file(path, "rb") as inp:
            assert inp.read() == payload


def test_asyncio_module() -> None:
    async_mod = _import_optional("asyncio")
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "async.bin"
        payload = b"hello async sdl3"
        path.write_bytes(payload)

        async def _run() -> bytes:
            result: bytes = await async_mod.load_file(path)
            return result

        assert asyncio.run(_run()) == payload


def test_image_and_surface_modules() -> None:
    image = _import_optional("image")
    tex_path = ASSETS / "textures" / "checker.png"
    if not tex_path.exists():
        pytest.skip("example assets not available")
    with image.load(tex_path) as surface:
        assert isinstance(surface, sdl3.Surface)
        assert (surface.width, surface.height) == (64, 64)


def test_ttf_module() -> None:
    ttf = _import_optional("ttf")
    if not FONT.exists():
        pytest.skip("example assets not available")
    with ttf.Font(FONT, 16) as font:
        w, h = font.measure("Hi")
        assert w > 0
        assert h > 0
        with font.render_text("Hi", (255, 255, 255)) as surface:
            assert isinstance(surface, sdl3.Surface)


def test_mixer_module() -> None:
    mixer = _import_optional("mixer")
    if not TONE.exists():
        pytest.skip("example assets not available")
    sdl3.init_subsystem(sdl3.INIT_AUDIO)
    try:
        with mixer.Mixer() as mix, mix.load(TONE, predecode=True) as audio:
            assert audio.duration > 0
            with mix.play(audio, loops=0, gain=0.25) as track:
                assert track.playing
                track.stop()
    finally:
        sdl3.quit()


def test_net_module() -> None:
    net = _import_optional("net")
    addr = net.resolve_hostname("127.0.0.1", timeout_ms=5000)
    assert addr.address == "127.0.0.1"
    port = _free_port()
    try:
        recv = net.DatagramSocket(port)
    except sdl3.SdlError as exc:
        if "access permissions" in str(exc).lower():
            pytest.skip(f"UDP bind blocked by host runner permissions: {exc}")
        raise
    with recv, net.DatagramSocket() as send:
        send.send(b"ok", "127.0.0.1", port)
        pkt = recv.recv(16, timeout_ms=2000)
        assert pkt is not None
        assert pkt[0] == b"ok"


def test_gpu_module() -> None:
    gpu = _import_optional("gpu")
    drivers = gpu.get_drivers()
    assert isinstance(drivers, list)
    assert len(drivers) == gpu.get_num_drivers()
    assert isinstance(gpu.supports_shader_formats(gpu.GPU_SHADERFORMAT_SPIRV), bool)


def test_shadercross_module() -> None:
    try:
        shadercross = __import__("sdl3.shadercross", fromlist=["shadercross"])
    except ImportError:
        with pytest.raises(ImportError, match="PYSDL3_WITH_SHADERCROSS=ON"):
            _ = sdl3.shadercross
        return
    assert isinstance(shadercross.get_hlsl_shader_formats(), int)


def test_sensor_module() -> None:
    sensor = _import_optional("sensor")
    sdl3.init(sdl3.INIT_SENSOR)
    try:
        assert isinstance(sensor.get_ids(), list)
        sensor.update()
        assert pytest.approx(9.80665, rel=1e-4) == sensor.STANDARD_GRAVITY
    finally:
        sdl3.quit()


def test_app_module() -> None:
    app = _import_optional("app")
    if sys.platform == "emscripten":
        with pytest.raises(NotImplementedError):
            app.run(iterate=lambda: app.AppResult.SUCCESS, argv=["smoke"])
        return
    assert app.run(iterate=lambda: app.AppResult.SUCCESS, argv=["smoke"]) == app.AppResult.SUCCESS
