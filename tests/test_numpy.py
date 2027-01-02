"""Optional NumPy interoperability (issue #47)."""

from __future__ import annotations

import gc
import os
from typing import TYPE_CHECKING

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import gpu, storage

if TYPE_CHECKING:
    from pathlib import Path

np = pytest.importorskip("numpy")

FOURCC_YV12 = 0x32315659


def _pattern(height: int = 4, width: int = 5, channels: int = 3):  # noqa: ANN202
    return (
        (np.arange(height * width * channels) % 251)
        .astype(np.uint8)
        .reshape(height, width, channels)
    )


def test_asarray_is_zero_copy() -> None:
    surface = sdl3.Surface(5, 4, sdl3.PIXELFORMAT_RGB24)
    array = np.asarray(surface)
    assert (array.shape, array.dtype, array.strides) == ((4, 5, 3), np.uint8, (surface.pitch, 3, 1))
    assert not array.flags.c_contiguous
    array[:] = _pattern()
    assert np.array_equal(np.asarray(surface), _pattern())
    assert np.asarray(surface).ctypes.data == array.ctypes.data


def test_rgba32_channel_order() -> None:
    surface = sdl3.Surface(1, 1)
    np.asarray(surface)[0, 0] = (1, 2, 3, 4)
    assert bytes(memoryview(surface)) == bytes((1, 2, 3, 4))


@pytest.mark.parametrize("channels", [3, 4])
def test_round_trip(channels: int) -> None:
    source = _pattern(channels=channels)
    surface = sdl3.Surface.from_array(source)
    assert np.array_equal(np.asarray(surface), source)
    source[0, 0, 0] += 1
    assert np.asarray(surface)[0, 0, 0] != source[0, 0, 0]


def test_non_contiguous_arrays() -> None:
    source = _pattern(channels=4)
    for view in (source[:, ::-1], source[::-1], source[::2, 1:4], np.asfortranarray(source)):
        surface = sdl3.Surface.from_array(view)
        assert np.array_equal(np.asarray(surface), view)
    surface = sdl3.Surface.from_array(source)
    surface.update(np.asarray(surface)[:, ::-1])
    assert np.array_equal(np.asarray(surface), source[:, ::-1])


@pytest.mark.parametrize("dtype", [np.int8, np.bool_, np.float32, np.uint16])
def test_wrong_dtype(dtype: type) -> None:
    with pytest.raises(TypeError, match="uint8"):
        sdl3.Surface.from_array(np.zeros((2, 2, 4), dtype=dtype))


def test_wrong_shape() -> None:
    surface = sdl3.Surface(5, 4)
    for shape in [(4, 5, 3), (5, 4, 4), (4, 5), (80,)]:
        with pytest.raises(ValueError, match="shape"):
            surface.update(np.zeros(shape, dtype=np.uint8))


@pytest.mark.parametrize("use_interface", [False, True])
def test_array_survives_close_and_del(use_interface: bool) -> None:
    surface = sdl3.Surface.from_array(_pattern())
    if use_interface:
        holder = type("Holder", (), {"__array_interface__": surface.__array_interface__})()
        array = np.asarray(holder)
        del holder
    else:
        array = np.asarray(surface)
    surface.close()
    del surface
    gc.collect()
    churn = [sdl3.Surface(5, 4, sdl3.PIXELFORMAT_RGB24) for _ in range(20)]
    for other in churn:
        np.asarray(other)[:] = 255
    assert np.array_equal(array, _pattern())


def test_closed_and_unsupported_surfaces_raise() -> None:
    surface = sdl3.Surface(2, 2)
    surface.close()
    with pytest.raises(ValueError, match="closed"):
        np.asarray(surface)
    with pytest.raises(ValueError, match="viewed as bytes"):
        np.asarray(sdl3.Surface(4, 4, FOURCC_YV12))


def test_from_buffer_accepts_arrays() -> None:
    source = _pattern(channels=4)
    surface = sdl3.Surface.from_buffer(source, 5, 4, sdl3.PIXELFORMAT_RGBA32)
    assert np.array_equal(np.asarray(surface), source)


def test_texture_upload() -> None:
    sdl3.init()
    try:
        surface = sdl3.Surface.from_array(_pattern())
        with sdl3.Window("numpy", 8, 8) as window, sdl3.Renderer(window) as renderer:
            texture = renderer.create_texture_from_surface(surface)
            assert texture.size == (5, 4)
            texture.close()
    finally:
        sdl3.quit()


@pytest.mark.parametrize("dtype", [np.int16, np.float32])
def test_audio_stream_takes_arrays(dtype: type) -> None:
    fmt = sdl3.SDL_AUDIO_S16 if dtype is np.int16 else sdl3.SDL_AUDIO_F32
    wave = np.sin(np.linspace(0.0, 6.28, 64)).astype(dtype)
    sdl3.init_subsystem(sdl3.INIT_AUDIO)
    try:
        with sdl3.AudioStream(8000, fmt, 1) as stream:
            stream.put_data(wave)
            stream.flush()
            got = np.frombuffer(stream.get_data(wave.nbytes), dtype=dtype)
            assert np.array_equal(got, wave)
            with pytest.raises((BufferError, ValueError), match="contiguous"):
                stream.put_data(wave[::2])
    finally:
        sdl3.quit()


def test_other_byte_inputs_take_arrays() -> None:
    data = np.arange(16, dtype=np.uint8)
    stream = sdl3.IOStream.from_bytes(data)
    assert stream.read(16) == data.tobytes()
    stream.close()


def test_storage_takes_arrays(tmp_path: Path) -> None:
    data = np.arange(16, dtype=np.uint8)
    sdl3.init(0)
    try:
        with storage.Storage.open_file(tmp_path) as store:
            store.write_file("data.bin", data)
            assert store.read_file("data.bin") == data.tobytes()
    finally:
        sdl3.quit()


def _gpu_device() -> gpu.Device | None:
    """The dummy video driver has no GPU backend, so also try "offscreen"."""
    previous = os.environ["SDL_VIDEODRIVER"]
    for driver in (previous, "offscreen"):
        os.environ["SDL_VIDEODRIVER"] = driver
        try:
            sdl3.init()
            return gpu.Device()
        except sdl3.SdlError:
            sdl3.quit()
        finally:
            os.environ["SDL_VIDEODRIVER"] = previous
    return None


def test_gpu_transfer_buffer_takes_arrays() -> None:
    data = np.arange(16, dtype=np.float32)
    device = _gpu_device()
    if device is None:
        pytest.skip("no GPU device")
    try:
        with device:
            buffer = device.create_transfer_buffer(gpu.GPU_TRANSFERBUFFERUSAGE_UPLOAD, data.nbytes)
            buffer.write(data)
            with pytest.raises(ValueError, match="fit"):
                buffer.write(np.zeros(17, dtype=np.float32))
    finally:
        sdl3.quit()
