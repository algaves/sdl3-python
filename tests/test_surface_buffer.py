"""Surface buffer protocol and constructors (issue #47), without NumPy."""

from __future__ import annotations

import collections.abc
import gc
import os
import struct
import sys
import threading

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

FOURCC_YV12 = 0x32315659
PIXELS = bytes(range(5 * 2 * 3))


def _rgb() -> sdl3.Surface:
    """A 5x2 RGB24 surface, whose rows are padded."""
    surface = sdl3.Surface.from_buffer(PIXELS, 5, 2, sdl3.PIXELFORMAT_RGB24)
    assert surface.pitch != 5 * 3
    return surface


def _array_data(surface: sdl3.Surface) -> memoryview:
    return memoryview(surface.__array_interface__["data"])


def test_constructor() -> None:
    surface = sdl3.Surface(4, 3)
    assert (surface.width, surface.height) == (4, 3)
    assert surface.format == sdl3.PIXELFORMAT_RGBA32
    assert bytes(memoryview(surface)) == bytes(4 * 3 * 4)


@pytest.mark.parametrize(("width", "height"), [(-1, 1), (1, -1)])
def test_constructor_rejects_negative_size(width: int, height: int) -> None:
    with pytest.raises(ValueError, match="negative"):
        sdl3.Surface(width, height)


def test_constructor_rejects_bad_format() -> None:
    with pytest.raises(sdl3.SdlError):
        sdl3.Surface(2, 2, 12345)


def test_layout_and_zero_copy() -> None:
    surface = _rgb()
    view = memoryview(surface)
    assert view.shape == (2, 5, 3)
    assert view.strides == (surface.pitch, 3, 1)
    assert (view.format, view.nbytes, view.readonly) == ("B", 30, False)
    assert view.tobytes() == PIXELS
    view[1, 4, 2] = 200
    assert memoryview(surface)[1, 4, 2] == 200


def test_padded_surface_needs_strides() -> None:
    surface = _rgb()
    # struct asks for a plain contiguous buffer, like every "y*" argument.
    with pytest.raises(BufferError):
        struct.unpack_from("B", surface)
    with pytest.raises(BufferError):
        sdl3.IOStream.from_bytes(surface)
    assert struct.unpack_from("B", sdl3.Surface(2, 2)) == (0,)


def test_contiguous_surface_feeds_other_apis() -> None:
    surface = sdl3.Surface.from_buffer(bytes(range(16)), 2, 2, sdl3.PIXELFORMAT_RGBA32)
    stream = sdl3.IOStream.from_bytes(surface)
    surface.close()
    assert stream.read(16) == bytes(range(16))
    stream.close()


def test_single_byte_format_is_two_dimensional() -> None:
    surface = sdl3.Surface.from_buffer(b"abcdef", 3, 2, 0x13000801)  # INDEX8
    view = memoryview(surface)
    assert view.shape == (2, 3)
    assert view.tobytes() == b"abcdef"


def test_zero_sized_surface() -> None:
    surface = sdl3.Surface(0, 0)
    assert memoryview(surface).nbytes == 0
    assert _array_data(surface).nbytes == 0
    assert sdl3.Surface.from_buffer(b"", 0, 5, sdl3.PIXELFORMAT_RGBA32).height == 5


def test_unsupported_format() -> None:
    surface = sdl3.Surface(4, 4, FOURCC_YV12)
    with pytest.raises(BufferError):
        memoryview(surface)
    with pytest.raises(ValueError, match="viewed as bytes"):
        _ = surface.__array_interface__
    with pytest.raises(ValueError, match="format"):
        sdl3.Surface.from_buffer(bytes(64), 4, 4, FOURCC_YV12)


def _close(surface: sdl3.Surface) -> None:
    surface.close()


def _context(surface: sdl3.Surface) -> None:
    with surface:
        pass


def _quit(surface: sdl3.Surface) -> None:  # noqa: ARG001
    sdl3.quit()


def _quit_init_close(surface: sdl3.Surface) -> None:
    sdl3.quit()
    sdl3.init()
    surface.close()


def _drop(surface: sdl3.Surface) -> None:
    pass


@pytest.mark.parametrize("export", [memoryview, _array_data])
@pytest.mark.parametrize("end", [_close, _context, _quit, _quit_init_close, _drop])
def test_views_outlive_the_surface(export: object, end: object) -> None:
    sdl3.init()
    surface = _rgb()
    view = export(surface)  # type: ignore[operator]
    expected = view.tobytes()
    end(surface)  # type: ignore[operator]
    del surface
    gc.collect()
    churn = [sdl3.Surface(5, 2, sdl3.PIXELFORMAT_RGB24) for _ in range(20)]
    for other in churn:
        memoryview(other)[0, 0, 0] = 255
    assert view.tobytes() == expected
    view.release()
    sdl3.quit()


def test_closed_surface_refuses_new_views() -> None:
    surface = _rgb()
    view = memoryview(surface)
    data = surface.__array_interface__["data"]
    surface.close()
    with pytest.raises(ValueError, match="closed"):
        memoryview(surface)
    with pytest.raises(ValueError, match="closed"):
        _ = surface.__array_interface__
    with pytest.raises(ValueError, match="closed"):
        _ = surface.width
    # The exporter keeps working, whatever happened to the Surface.
    assert memoryview(data).tobytes()[:15] == PIXELS[:15]
    view.release()
    surface.close()


def test_array_interface_fields() -> None:
    surface = _rgb()
    interface = surface.__array_interface__
    assert interface["version"] == 3
    assert interface["typestr"] == "|u1"
    assert interface["shape"] == (2, 5, 3)
    assert interface["strides"] == (surface.pitch, 3, 1)
    assert memoryview(interface["data"]).nbytes == surface.pitch + 15
    assert sdl3.Surface(2, 2).__array_interface__["strides"] is None


def test_from_buffer_with_pitch() -> None:
    data = b"abc???def"
    surface = sdl3.Surface.from_buffer(data, 1, 2, sdl3.PIXELFORMAT_RGB24, pitch=6)
    assert memoryview(surface).tobytes() == b"abcdef"


@pytest.mark.parametrize(("size", "pitch"), [(5, None), (9, 2), (8, 6), (9, 2**62), (9, -6)])
def test_from_buffer_rejects_short_data(size: int, pitch: int | None) -> None:
    with pytest.raises(ValueError, match="too small"):
        sdl3.Surface.from_buffer(bytes(size), 1, 2, sdl3.PIXELFORMAT_RGB24, pitch=pitch)


def test_from_array_and_update() -> None:
    source = _rgb()
    copy = sdl3.Surface.from_array(memoryview(source))
    assert copy.format == sdl3.PIXELFORMAT_RGB24
    assert memoryview(copy).tobytes() == PIXELS
    target = sdl3.Surface(5, 2, sdl3.PIXELFORMAT_RGB24)
    target.update(memoryview(source))
    assert memoryview(target).tobytes() == PIXELS
    target.update(memoryview(target))
    assert memoryview(target).tobytes() == PIXELS


def test_update_rejects_wrong_arrays() -> None:
    surface = sdl3.Surface(2, 2)
    shaped = memoryview(bytes(12)).cast("B", (2, 2, 3))
    with pytest.raises(ValueError, match="shape"):
        surface.update(shaped)
    with pytest.raises(ValueError, match="shape"):
        surface.update(bytes(16))
    with pytest.raises(TypeError, match="uint8"):
        surface.update(memoryview(bytes(16)).cast("b", (2, 2, 4)))
    with pytest.raises(TypeError):
        surface.update(1)  # type: ignore[arg-type]
    with pytest.raises(ValueError, match="format is required"):
        sdl3.Surface.from_array(memoryview(bytes(8)).cast("B", (2, 2, 2)))
    surface.close()
    with pytest.raises(ValueError, match="closed"):
        surface.update(memoryview(bytes(16)).cast("B", (2, 2, 4)))


@pytest.mark.skipif(sys.version_info < (3, 12), reason="collections.abc.Buffer is 3.12+")
def test_surface_is_a_buffer() -> None:
    assert isinstance(sdl3.Surface(1, 1), collections.abc.Buffer)


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
def test_concurrent_export_and_close() -> None:
    failures: list[object] = []
    for _ in range(200):
        surface = _rgb()
        start = threading.Barrier(2)

        def reader(target: sdl3.Surface, barrier: threading.Barrier) -> None:
            barrier.wait()
            for _ in range(20):
                try:
                    view = memoryview(target)
                except ValueError:
                    return
                if view.tobytes() != PIXELS:
                    failures.append(view.tobytes())
                view.release()

        thread = threading.Thread(target=reader, args=(surface, start))
        thread.start()
        start.wait()
        surface.close()
        thread.join()
    assert failures == []
