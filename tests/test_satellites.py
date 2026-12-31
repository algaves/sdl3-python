from __future__ import annotations

import os
import socket
import wave
from pathlib import Path
from typing import Any

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

try:
    from sdl3 import shadercross
except ImportError as exc:  # pragma: no cover - depends on build configuration
    shadercross = None  # type: ignore[assignment]
    _SHADERCROSS_IMPORT_ERROR: ImportError | None = exc
else:
    _SHADERCROSS_IMPORT_ERROR = None

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "examples" / "assets"
TONE = ASSETS / "audio" / "tone.wav"
FONT = ASSETS / "fonts" / "NotoSans-Regular.ttf"


def _import_optional(name: str) -> Any:
    try:
        module = __import__(f"sdl3.{name}", fromlist=[name])
    except ImportError as exc:
        pytest.skip(f"sdl3.{name} not built: {exc}")
    return module


def _free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port: int = sock.getsockname()[1]
        return port


def test_surface_and_texture_roundtrip(tmp_path: Path) -> None:
    image = _import_optional("image")
    sdl3.init(sdl3.INIT_VIDEO)
    window = sdl3.Window("surface", 320, 240, sdl3.WINDOW_HIDDEN)
    try:
        with sdl3.Renderer(window) as renderer:
            surface = image.load(str(ASSETS / "textures" / "checker.png"))
            try:
                assert isinstance(surface, sdl3.Surface)
                assert (surface.width, surface.height) == (64, 64)
                assert surface.pitch >= 64 * 4
                assert isinstance(surface.format, int)
                out = tmp_path / "saved.png"
                image.save_png(surface, str(out))
                assert out.read_bytes().startswith(b"\x89PNG")
                texture = renderer.create_texture_from_surface(surface)
                try:
                    assert isinstance(texture, sdl3.Texture)
                    assert texture.size == (64, 64)
                    assert texture.width == 64
                    assert texture.height == 64
                    renderer.draw_color = (0, 0, 0)
                    renderer.clear()
                    renderer.draw_texture(texture, 10, 10)
                    renderer.draw_texture(texture, 10, 90, w=32, h=32, src=(0, 0, 16, 16))
                    renderer.present()
                finally:
                    texture.close()
                with pytest.raises(ValueError, match="closed"):
                    _ = texture.width
            finally:
                surface.close()
            with pytest.raises(ValueError, match="closed"):
                _ = surface.width
    finally:
        window.close()
        sdl3.quit()


def test_image_formats() -> None:
    image = _import_optional("image")
    expected = {
        "checker.png": (64, 64),
        "photo.jpg": (64, 64),
        "gradient.svg": (128, 128),
        "badge.gif": (32, 32),
    }
    for name, size in expected.items():
        with image.load(str(ASSETS / "textures" / name)) as surface:
            assert (surface.width, surface.height) == size
    with pytest.raises(sdl3.SdlError):
        image.load(str(ASSETS / "textures" / "missing.png"))


def test_ttf_font() -> None:
    ttf = _import_optional("ttf")
    with ttf.Font(str(FONT), 24) as font:
        assert font.size == pytest.approx(24.0)
        assert font.style == ttf.TTF_STYLE_NORMAL
        w, h = font.measure("Hello")
        assert w > 0
        assert h > 0
        font.style = ttf.TTF_STYLE_BOLD
        assert font.style & ttf.TTF_STYLE_BOLD
        surface = font.render_text("Hello", (255, 200, 10))
        try:
            assert isinstance(surface, sdl3.Surface)
            assert surface.width > 0
            assert surface.height > 0
        finally:
            surface.close()
        font.size = 30
        assert font.size == pytest.approx(30.0)
    with pytest.raises(ValueError, match="closed"):
        _ = font.size
    with pytest.raises(sdl3.SdlError):
        ttf.Font(str(ASSETS / "fonts" / "missing.ttf"))
    closed = ttf.Font(str(FONT), 24)
    closed.close()
    with pytest.raises(ValueError, match="closed"):
        closed.measure("x")


def test_mixer_playback() -> None:
    mixer = _import_optional("mixer")
    sdl3.init_subsystem(sdl3.INIT_AUDIO)
    try:
        with mixer.Mixer() as mix:
            freq, fmt, channels = mix.format
            assert freq > 0
            assert fmt != 0
            assert channels >= 1
            with mix.load(str(TONE), predecode=True) as audio:
                assert audio.duration > 0
                assert audio.format[0] > 0
                track = mix.play(audio, loops=0, gain=0.5)
                try:
                    assert track.playing
                    assert track.gain == pytest.approx(0.5)
                    track.pause()
                    assert track.paused
                    track.resume()
                    assert not track.paused
                    track.gain = 0.25
                    assert track.gain == pytest.approx(0.25)
                    track.stop()
                finally:
                    track.close()
                with pytest.raises(ValueError, match="closed"):
                    _ = track.playing
            with pytest.raises(sdl3.SdlError):
                mix.load(str(ASSETS / "audio" / "missing.wav"))
        with pytest.raises(ValueError, match="closed"):
            mix.load(str(TONE))
        with mixer.Mixer(freq=48000, format=sdl3.AUDIO_F32SYS, channels=2) as mix2:
            assert mix2.format[0] == 48000
            track = mix2.create_track()
            try:
                with mix2.load(str(TONE)) as audio:
                    track.play(audio)
                    assert track.playing
                    track.stop()
            finally:
                track.close()
    finally:
        sdl3.quit()


def test_net_address_and_tcp() -> None:
    net = _import_optional("net")
    addr = net.resolve_hostname("127.0.0.1", timeout_ms=5000)
    assert isinstance(addr, net.Address)
    assert addr.address == "127.0.0.1"
    assert str(addr) == "127.0.0.1"

    port = _free_port()
    with net.Server(port) as server, net.connect("127.0.0.1", port, timeout_ms=5000) as client:
        peer = server.accept(timeout_ms=5000)
        assert peer is not None
        with peer:
            assert peer.address == "127.0.0.1"
            client.send(b"ping")
            assert peer.recv(16, timeout_ms=5000) == b"ping"
            peer.send(b"pong")
            assert client.recv(16, timeout_ms=5000) == b"pong"
            assert peer.recv(16, timeout_ms=0) == b""
    with pytest.raises(sdl3.SdlError):
        net.connect("127.0.0.1", _free_port(), timeout_ms=300)
    with pytest.raises(ValueError, match="port"):
        net.Server(70000)


def test_net_datagram() -> None:
    net = _import_optional("net")
    port = _free_port()
    with net.DatagramSocket(port) as receiver, net.DatagramSocket() as sender:
        sender.send(b"hello udp", "127.0.0.1", port)
        packet = receiver.receive(timeout_ms=2000)
        assert packet is not None
        data, address, src_port = packet
        assert data == b"hello udp"
        assert address == "127.0.0.1"
        assert isinstance(src_port, int)
        assert src_port > 0
        assert receiver.receive(timeout_ms=0) is None
    with pytest.raises(ValueError, match="port"):
        net.DatagramSocket(-1)


def test_gpu_basics() -> None:
    gpu = _import_optional("gpu")
    count = gpu.get_num_drivers()
    assert count >= 0
    if count:
        assert isinstance(gpu.get_driver(0), str)
    with pytest.raises(IndexError):
        gpu.get_driver(1000)
    supported = gpu.supports_shader_formats(gpu.GPU_SHADERFORMAT_SPIRV)
    assert supported in (True, False)
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        try:
            device = gpu.Device()
        except sdl3.SdlError as exc:
            pytest.skip(f"no usable GPU backend: {exc}")
        with device:
            assert isinstance(device.driver, str)
            assert device.driver
            with sdl3.Window("gpu", 64, 64, sdl3.WINDOW_HIDDEN) as window:
                device.claim_window(window)
                try:
                    assert isinstance(device.swapchain_format(window), int)
                finally:
                    device.release_window(window)
        with pytest.raises(ValueError, match="closed"):
            _ = device.driver
    finally:
        sdl3.quit()


def test_shadercross_optional() -> None:
    if shadercross is None:
        assert _SHADERCROSS_IMPORT_ERROR is not None
        assert "shadercross" in str(_SHADERCROSS_IMPORT_ERROR).lower()
        return
    formats = shadercross.get_hlsl_shader_formats()
    assert isinstance(formats, int)


def test_wave_asset_duration() -> None:
    with wave.open(str(TONE), "rb") as w:
        assert w.getframerate() == 44100
        assert w.getnchannels() == 1
        assert w.getsampwidth() == 2
        assert w.getnframes() == 22050


def test_missing_shadercross_raises_clear_import_error() -> None:
    if _SHADERCROSS_IMPORT_ERROR is None:
        # Built in this configuration: both import paths must resolve to the
        # same module object.
        assert shadercross is sdl3.shadercross
        return
    message = str(_SHADERCROSS_IMPORT_ERROR)
    assert "PYSDL3_WITH_SHADERCROSS=ON" in message
    with pytest.raises(ImportError, match="PYSDL3_WITH_SHADERCROSS=ON"):
        _ = sdl3.shadercross
