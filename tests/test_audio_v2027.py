"""Audio device discovery, capture and AudioStream (issue #44), on the dummy driver."""

from __future__ import annotations

import gc
import os
import sys
import threading
import time
from typing import Iterator

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3

PLAYBACK = sdl3.AUDIO_DEVICE_DEFAULT_PLAYBACK
RECORDING = sdl3.AUDIO_DEVICE_DEFAULT_RECORDING


@pytest.fixture(autouse=True)
def _sdl() -> Iterator[None]:
    try:
        sdl3.init(sdl3.INIT_AUDIO)
    except sdl3.SdlError as exc:
        pytest.skip(f"no audio: {exc}")
    yield
    sdl3.quit()


def samples(n: int = 400) -> bytes:
    return (1000).to_bytes(2, sys.byteorder, signed=True) * n


def test_discovery() -> None:
    playback = sdl3.get_audio_playback_devices()
    recording = sdl3.get_audio_recording_devices()
    if not playback or not recording:
        pytest.skip("no audio devices")
    for device_id in [*playback, *recording, PLAYBACK, RECORDING]:
        assert sdl3.get_audio_device_name(device_id)
        freq, fmt, channels, frames = sdl3.get_audio_device_format(device_id)
        assert min(freq, channels, frames) > 0
        assert fmt != sdl3.SDL_AUDIO_UNKNOWN
    with sdl3.AudioDevice(device_id=playback[0]) as dev:
        assert not dev.recording
    with sdl3.AudioDevice(device_id=recording[0]) as dev:
        assert dev.recording


def test_discovery_errors() -> None:
    with pytest.raises(sdl3.SdlError):
        sdl3.get_audio_device_name(12345)
    with pytest.raises(sdl3.SdlError):
        sdl3.get_audio_device_format(12345)
    with pytest.raises(sdl3.SdlError):
        sdl3.AudioDevice(device_id=12345)
    for bad in (-1, 2**32):
        with pytest.raises(OverflowError):
            sdl3.get_audio_device_name(bad)
        with pytest.raises(OverflowError):
            sdl3.AudioDevice(device_id=bad)
    sdl3.quit()
    for query in (sdl3.get_audio_playback_devices, sdl3.get_audio_recording_devices):
        with pytest.raises(sdl3.SdlError):
            query()


def test_convert_without_device() -> None:
    with sdl3.AudioStream(8000, sdl3.AUDIO_S16SYS, 1, output_channels=2) as stream:
        assert stream.input_spec == (8000, sdl3.AUDIO_S16SYS, 1)
        assert stream.output_spec == (8000, sdl3.AUDIO_S16SYS, 2)
        assert stream.device is None
        assert not stream.paused
        assert stream.get_data() == b""
        stream.put_data(samples(100))
        stream.flush()
        assert stream.available == 400
        assert stream.get_data(0) == b""
        assert stream.get_data(40) == samples(20)
        assert stream.get_data() == samples(180)
        stream.put_data(bytearray(samples(10)))
        stream.clear()
        assert stream.available == 0
        assert stream.get_data(sys.maxsize) == b""
        stream.unbind()


def test_gain() -> None:
    stream = sdl3.AudioStream(8000, channels=1)
    assert stream.gain == 1.0
    stream.gain = 0.5
    assert stream.gain == 0.5
    stream.put_data(samples(100))
    stream.flush()
    assert stream.get_data() == (500).to_bytes(2, sys.byteorder, signed=True) * 100
    with pytest.raises(sdl3.SdlError):
        stream.gain = -1.0
    with pytest.raises(TypeError):
        stream.gain = "loud"  # type: ignore[assignment]
    with pytest.raises(AttributeError):
        del stream.gain


def test_argument_errors() -> None:
    with pytest.raises(sdl3.SdlError):
        sdl3.AudioStream(freq=0)
    with pytest.raises(ValueError, match="out of range"):
        sdl3.AudioStream(output_freq=-1)
    with pytest.raises(TypeError):
        sdl3.AudioStream(output_channels="2")  # type: ignore[arg-type]
    stream = sdl3.AudioStream()
    with pytest.raises(ValueError, match="size must be"):
        stream.get_data(-2)
    with pytest.raises(TypeError):
        stream.put_data("text")  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        stream.bind(1)  # type: ignore[arg-type]
    for action in (stream.pause, stream.resume):
        with pytest.raises(ValueError, match="not bound"):
            action()


def test_playback_binding() -> None:
    with sdl3.AudioDevice() as first, sdl3.AudioDevice() as second:
        stream = sdl3.AudioStream(8000, channels=1)
        stream.bind(first)
        assert stream.device is first
        with pytest.raises(sdl3.SdlError):
            stream.bind(second)
        assert stream.device is first
        stream.pause()
        assert stream.paused
        stream.resume()
        assert not stream.paused
        stream.put_data(samples())
        stream.unbind()
        assert stream.device is None
        stream.bind(second)
        assert stream.device is second


def test_device_closed_first() -> None:
    dev = sdl3.AudioDevice()
    stream = sdl3.AudioStream()
    stream.bind(dev)
    dev.close()
    assert stream.device is None
    stream.put_data(samples())
    with pytest.raises(ValueError, match="AudioDevice is closed"):
        stream.bind(dev)
    with sdl3.AudioDevice() as other:
        stream.bind(other)
        assert stream.device is other
    stream.close()


def test_stream_keeps_device_alive() -> None:
    stream = sdl3.AudioStream()
    dev = sdl3.AudioDevice()
    stream.bind(dev)
    del dev
    gc.collect()
    assert stream.device is not None
    assert stream.device.frequency > 0
    stream.close()


def test_device_released() -> None:
    # AudioDevice has no weakref support: track it through the refcount.
    dev = sdl3.AudioDevice()
    before = sys.getrefcount(dev)
    stream = sdl3.AudioStream()
    for release in (stream.unbind, stream.__init__, stream.close):  # type: ignore[misc]
        stream.bind(dev)
        assert sys.getrefcount(dev) == before + 1
        release()
        assert sys.getrefcount(dev) == before


@pytest.mark.skipif(
    sys.platform == "emscripten", reason="a blocking wait starves the browser's audio callback"
)
def test_recording() -> None:
    with sdl3.AudioDevice(device_id=RECORDING) as mic:
        assert mic.recording
        with pytest.raises(ValueError, match="recording device"):
            mic.queue(samples())
        with sdl3.AudioStream(8000, channels=1) as stream:
            stream.bind(mic)
            deadline = time.monotonic() + 5
            while not stream.available and time.monotonic() < deadline:
                time.sleep(0.01)
            data = stream.get_data()
            assert data
            assert not any(data)  # the dummy driver records silence


def test_close() -> None:
    stream = sdl3.AudioStream()
    stream.close()
    stream.close()
    calls = [
        lambda: stream.available,
        lambda: stream.gain,
        lambda: stream.paused,
        lambda: stream.device,
        lambda: stream.input_spec,
        lambda: stream.output_spec,
        lambda: stream.put_data(b""),
        stream.get_data,
        stream.flush,
        stream.clear,
        stream.pause,
        stream.resume,
        stream.unbind,
        stream.__enter__,
    ]
    for call in calls:
        with pytest.raises(ValueError, match="AudioStream is closed"):
            call()
    with pytest.raises(ValueError, match="AudioStream is closed"):
        stream.gain = 1.0
    with pytest.raises(ValueError, match="AudioStream is closed"):
        sdl3.AudioStream.__new__(sdl3.AudioStream).flush()


@pytest.mark.parametrize("reinit", [False, True])
def test_after_quit(reinit: bool) -> None:
    dev = sdl3.AudioDevice()
    mic = sdl3.AudioDevice(device_id=RECORDING)
    stream = sdl3.AudioStream()
    stream.bind(dev)
    sdl3.quit()
    if reinit:
        sdl3.init(sdl3.INIT_AUDIO)
    with pytest.raises(ValueError, match="closed"):
        stream.put_data(samples())
    with pytest.raises(ValueError, match="closed"):
        dev.queue(samples())
    with pytest.raises(ValueError, match="closed"):
        _ = mic.recording
    if reinit:
        with pytest.raises(ValueError, match="AudioDevice is closed"):
            sdl3.AudioStream().bind(dev)
    stream.close()
    dev.close()
    del stream, dev, mic
    gc.collect()


def test_audio_subsystem_quit() -> None:
    """quit_subsystem() keeps wrappers usable or failing cleanly, never dangling."""
    dev = sdl3.AudioDevice()
    stream = sdl3.AudioStream(8000, channels=1)
    stream.bind(dev)
    sdl3.quit_subsystem(sdl3.INIT_AUDIO)
    assert stream.device is None
    stream.put_data(samples(10))
    stream.flush()
    assert stream.get_data()  # still converts, to the format bind() left on the output side
    dev.queue(samples())
    with pytest.raises(sdl3.SdlError):
        stream.bind(dev)
    sdl3.init(sdl3.INIT_AUDIO)
    with pytest.raises(sdl3.SdlError):
        stream.bind(dev)
    with sdl3.AudioDevice() as other:
        stream.bind(other)
    stream.close()
    dev.close()


def test_stream_without_audio_init() -> None:
    sdl3.quit()
    stream = sdl3.AudioStream(8000, channels=1)
    stream.put_data(samples(10))
    stream.flush()
    assert stream.get_data() == samples(10)
    sdl3.init(sdl3.INIT_AUDIO)
    stream.close()


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
def test_threads_racing_close() -> None:
    with sdl3.AudioDevice() as dev:
        for _ in range(20):
            stream = sdl3.AudioStream()
            stream.bind(dev)
            errors: list[BaseException] = []

            def pump(
                stream: sdl3.AudioStream = stream, errors: list[BaseException] = errors
            ) -> None:
                try:
                    while True:
                        stream.put_data(samples())
                        stream.get_data(128)
                        _ = stream.device
                except ValueError:
                    pass
                except BaseException as exc:  # pragma: no cover
                    errors.append(exc)

            threads = [threading.Thread(target=pump) for _ in range(3)]
            for thread in threads:
                thread.start()
            time.sleep(0.002)
            stream.close()
            for thread in threads:
                thread.join(5)
                assert not thread.is_alive()
            assert not errors
