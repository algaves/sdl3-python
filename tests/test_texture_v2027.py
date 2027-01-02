"""Texture properties, update(), lock() and draw_texture_rotated() (issue #62).

The pixel tests read back what the software renderer presented: the dummy video
driver can save every frame as a BMP file.
"""

# ruff: noqa: PT011, PT012, TC003 - fixtures by name; exception types are the contract

from __future__ import annotations

import gc
import os
import struct
import sys
import threading
from collections.abc import Callable, Iterator
from pathlib import Path
from typing import Any

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3.blendmode import BlendMode
from sdl3.rect import Color, FPoint, FRect, Point, Rect
from sdl3.system import reset_hint, set_hint

SAVE_FRAMES = "SDL_VIDEO_DUMMY_SAVE_FRAMES"
FOURCC_YV12 = 0x32315659
FOURCC_YUY2 = 0x32595559
STREAMING = sdl3.TEXTUREACCESS_STREAMING
RGBA32 = sdl3.PIXELFORMAT_RGBA32
SIZE = 16

K, R, G, B, W = (0, 0, 0), (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)
# 2x2: red green / blue white
QUAD = [[R, G], [B, W]]


def rgba(rows: list[list[Any]]) -> bytes:
    return b"".join(bytes((*pixel, 255)) for row in rows for pixel in row)


def init_video() -> None:
    try:
        sdl3.init(sdl3.INIT_VIDEO)
    except sdl3.SdlError as exc:
        pytest.skip(f"video unavailable: {exc}")


@pytest.fixture
def renderer() -> Iterator[sdl3.Renderer]:
    init_video()
    try:
        window = sdl3.Window("texture-v2027", SIZE, SIZE)
        with window, sdl3.Renderer(window, "software") as ren:
            yield ren
    finally:
        sdl3.quit()


@pytest.fixture
def frame(
    renderer: sdl3.Renderer, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> Iterator[Callable[..., list[list[Any]]]]:
    """Present and return the top-left w x h pixels."""
    if os.environ["SDL_VIDEODRIVER"] != "dummy":
        pytest.skip("pixel readback needs the dummy video driver")
    monkeypatch.chdir(tmp_path)
    set_hint(SAVE_FRAMES, "1")

    def read(w: int, h: int) -> list[list[Any]]:
        for old in tmp_path.glob("*.bmp"):
            old.unlink()
        renderer.present()
        (path,) = tmp_path.glob("*.bmp")
        data = path.read_bytes()
        offset = struct.unpack_from("<I", data, 10)[0]
        width, height, _, bits = struct.unpack_from("<iiHH", data, 18)
        assert (width, abs(height)) == (SIZE, SIZE)
        step = bits // 8
        pitch = (width * step + 3) & ~3
        rows = []
        for y in range(h):
            row = offset + (y if height < 0 else height - 1 - y) * pitch
            rows.append(
                [tuple(reversed(data[row + x * step : row + x * step + 3])) for x in range(w)]
            )
        return rows

    yield read
    reset_hint(SAVE_FRAMES)


def test_properties(renderer: sdl3.Renderer) -> None:
    with renderer.create_texture(4, 2, access=STREAMING, format=RGBA32) as tex:
        assert (tex.format, tex.access, tex.size) == (RGBA32, STREAMING, (4, 2))
        assert tex.blend_mode == BlendMode.BLEND
        assert tex.color_mod == (255, 255, 255)
        assert tex.alpha_mod == 255

        tex.blend_mode = BlendMode.ADD
        assert tex.blend_mode == BlendMode.ADD
        for mode in (sdl3.SCALEMODE_NEAREST, sdl3.SCALEMODE_LINEAR, sdl3.SCALEMODE_PIXELART):
            tex.scale_mode = mode
            assert tex.scale_mode == mode
        for color in (
            (1, 2, 3),
            [1, 2, 3, 4],
            {"r": 1, "g": 2, "b": 3},
            Color(1, 2, 3),
        ):
            tex.color_mod = (9, 9, 9)
            tex.color_mod = color
            assert tex.color_mod == (1, 2, 3)
        assert tex.alpha_mod == 255  # the alpha of a color is ignored
        for alpha in range(256):
            tex.alpha_mod = alpha
            assert tex.alpha_mod == alpha
    for access in (sdl3.TEXTUREACCESS_STATIC, sdl3.TEXTUREACCESS_TARGET):
        assert renderer.create_texture(1, 1, access=access).access == access


def test_property_errors(renderer: sdl3.Renderer) -> None:
    tex: Any = renderer.create_texture(4, 4)
    for name, bad, exc in (
        ("blend_mode", BlendMode.INVALID, ValueError),
        ("blend_mode", 1 << 40, ValueError),
        ("blend_mode", "add", TypeError),
        ("scale_mode", -1, ValueError),
        ("scale_mode", 3, ValueError),
        ("scale_mode", None, TypeError),
        ("color_mod", (1, 2), ValueError),
        ("color_mod", (1, 2, 256), ValueError),
        ("color_mod", 5, TypeError),
        ("alpha_mod", 256, ValueError),
        ("alpha_mod", -1, ValueError),
        ("alpha_mod", "x", TypeError),
        ("format", 1, AttributeError),
        ("access", 1, AttributeError),
    ):
        with pytest.raises(exc):
            setattr(tex, name, bad)
    for name in ("blend_mode", "scale_mode", "color_mod", "alpha_mod"):
        with pytest.raises(AttributeError):
            delattr(tex, name)


@pytest.mark.parametrize("access", [0, 1, 2])
def test_update(renderer: sdl3.Renderer, frame: Any, access: int) -> None:
    tex = renderer.create_texture(2, 2, access=access, format=RGBA32)
    data = rgba(QUAD)
    for source in (data, bytearray(data), memoryview(data)):
        tex.update(bytes(16))
        tex.update(source)
        renderer.clear(0, 0, 0)
        renderer.draw_texture(tex)
        assert frame(3, 3) == [[R, G, K], [B, W, K], [K, K, K]]
    for rect in ((1, 0, 1, 2), Rect(1, 0, 1, 2), {"x": 1, "y": 0, "w": 1, "h": 2}):
        tex.update(data)
        tex.update(rgba([[B], [R]]), rect)
        renderer.draw_texture(tex)
        assert frame(2, 2) == [[R, B], [B, R]]


def test_update_between_draws(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(1, 1, access=STREAMING, format=RGBA32)
    tex.update(rgba([[R]]))
    renderer.draw_texture(tex, 0, 0)
    tex.update(rgba([[G]]))
    renderer.draw_texture(tex, 1, 0)
    assert frame(2, 1) == [[R, G]]


def test_update_padded_rows(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(3, 2, format=sdl3.PIXELFORMAT_RGB24)
    rows = [bytes((*R, *G, *B)), bytes((*B, *G, *R))]
    expected = [[R, G, B], [B, G, R]]
    for data in (rows[0] + b"??" + rows[1], rows[0] + b"??" + rows[1] + b"??"):
        tex.update(bytes(18))
        tex.update(data, pitch=11)  # not a multiple of the pixel size
        renderer.draw_texture(tex)
        assert frame(3, 2) == expected
    # A Surface has padded rows of its own, and releasing its buffer takes the lock.
    surface = sdl3.Surface.from_buffer(b"".join(rows), 3, 2, sdl3.PIXELFORMAT_RGB24)
    assert surface.pitch != 9
    tex.update(bytes(18))
    tex.update(surface)
    renderer.draw_texture(tex)
    assert frame(3, 2) == expected


def test_update_validates_size(renderer: sdl3.Renderer) -> None:
    tex: Any = renderer.create_texture(4, 2, format=RGBA32)
    for size in (0, 1, 31, 33, 64):
        with pytest.raises(ValueError, match="2 rows of 16 bytes"):
            tex.update(bytes(size))
    with pytest.raises(ValueError):
        tex.update(bytes(32), (0, 0, 2, 2))
    for rect in (
        (0, 0, 0, 1),
        (0, 0, 1, 0),
        (0, 0, -1, 1),
        (-1, 0, 2, 2),
        (0, -1, 1, 1),
        (3, 0, 2, 1),
        (0, 1, 1, 2),
        (0, 0, 5, 1),
        (2147483647, 0, 1, 1),
        (0, 2147483647, 2147483647, 2147483647),
        (-2147483648, 0, 2147483647, 1),
    ):
        with pytest.raises(ValueError, match="inside"):
            tex.update(bytes(4), rect)
        with pytest.raises(ValueError, match="inside"):
            tex.update(bytes(4), rect, pitch=4)
    for pitch, size in (
        (15, 32),
        (0, 32),
        (-16, 32),
        (20, 35),
        (20, 41),
        (sys.maxsize // 2, 64),
        (16, 48),
    ):
        with pytest.raises(ValueError):
            tex.update(bytes(size), pitch=pitch)
    with pytest.raises(OverflowError):
        tex.update(bytes(32), pitch=1 << 80)
    for args in (("x",), (5,), (None,), (bytes(32), 5), (bytes(32), None, "x")):
        with pytest.raises(TypeError):
            tex.update(*args)


def test_update_multidimensional(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(3, 2, format=RGBA32)
    rows = [[R, G, B], [W, K, R]]
    data = memoryview(rgba(rows))
    for good in (data.cast("B", (2, 3, 4)), data.cast("B", (2, 12)), data.cast("I")):
        tex.update(bytes(24))
        tex.update(good)
        renderer.draw_texture(tex)
        assert frame(3, 2) == rows
    for bad in (data.cast("B", (3, 2, 4)), data.cast("B", (12, 2)), data.cast("B", (2, 4, 3))):
        with pytest.raises(ValueError):
            tex.update(bad)
    with pytest.raises(ValueError, match="contiguous"):
        tex.update(memoryview(bytes(48))[::2], pitch=12)
    tex.update(memoryview(bytes(48))[::2])


def test_fourcc_is_rejected(renderer: sdl3.Renderer) -> None:
    for fourcc in (FOURCC_YV12, FOURCC_YUY2):
        try:
            tex = renderer.create_texture(4, 4, access=STREAMING, format=fourcc)
        except sdl3.SdlError:
            continue  # SDL built without YUV support
        assert tex.format == fourcc
        for size in (16, 24, 32):
            with pytest.raises(ValueError, match="FOURCC"):
                tex.update(bytes(size))
        with pytest.raises(ValueError, match="FOURCC"):
            tex.lock()


def test_other_formats(renderer: sdl3.Renderer) -> None:
    for fmt, bpp in (
        (sdl3.PIXELFORMAT_INDEX8, 1),
        (sdl3.PIXELFORMAT_RGB332, 1),
        (sdl3.PIXELFORMAT_RGB565, 2),
        (sdl3.PIXELFORMAT_BGR24, 3),
        (sdl3.PIXELFORMAT_ARGB2101010, 4),
        (sdl3.PIXELFORMAT_RGBA128_FLOAT, 16),
    ):
        tex = renderer.create_texture(5, 3, access=STREAMING, format=fmt)
        tex.update(bytes(15 * bpp))
        tex.update(bytes(4 * bpp), (3, 1, 2, 2))
        with tex.lock((1, 1, 4, 2)) as view:
            assert view.shape == ((2, 4) if bpp == 1 else (2, 4, bpp))
            view.cast("B")[:] = bytes(8 * bpp)
        if fmt == sdl3.PIXELFORMAT_INDEX8:  # textures have no palette property
            with pytest.raises(sdl3.SdlError, match="palette"):
                renderer.draw_texture(tex)
            continue
        renderer.draw_texture(tex)
        renderer.draw_texture_rotated(tex, angle=30)
        renderer.present()


def test_lock(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(2, 2, access=STREAMING, format=RGBA32)
    with tex.lock() as view:
        assert (view.shape, view.format, view.readonly) == ((2, 2, 4), "B", False)
        assert view.tobytes() == bytes(16)
        view.cast("B")[:] = rgba(QUAD)
    with pytest.raises(ValueError, match="released"):
        view[0, 0, 0] = 1
    renderer.draw_texture(tex)
    assert frame(2, 2) == QUAD

    with tex.lock(Rect(0, 1, 2, 1)) as view:
        assert view.shape == (1, 2, 4)
        view[0, 0, 1] = view[0, 0, 3] = view[0, 1, 3] = 255
        # Still the old pixels: the lock is a private buffer.
        renderer.draw_texture(tex)
        assert frame(2, 2) == QUAD
    renderer.draw_texture(tex)
    assert frame(2, 2) == [[R, G], [G, K]]


def test_lock_is_discarded_on_error(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(2, 2, access=STREAMING, format=RGBA32)
    tex.update(rgba(QUAD))
    with pytest.raises(KeyError), tex.lock():
        raise KeyError
    renderer.draw_texture(tex)
    assert frame(2, 2) == QUAD


def test_nested_locks(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(2, 1, access=STREAMING, format=RGBA32)
    with tex.lock() as outer:
        outer.cast("B")[:] = rgba([[R, R]])
        with tex.lock((1, 0, 1, 1)) as inner:
            inner.cast("B")[:] = rgba([[G]])
        renderer.clear(0, 0, 0)
        tex.blend_mode = BlendMode.NONE
        renderer.draw_texture(tex)
        assert frame(2, 1) == [[K, G]]
    renderer.draw_texture(tex)
    assert frame(2, 1) == [[R, R]]


def test_lock_misuse(renderer: sdl3.Renderer) -> None:
    for access in (sdl3.TEXTUREACCESS_STATIC, sdl3.TEXTUREACCESS_TARGET):
        with pytest.raises(ValueError, match="STREAMING"):
            renderer.create_texture(2, 2, access=access).lock()
    tex: Any = renderer.create_texture(2, 2, access=STREAMING)
    for rect in ((0, 0, 3, 1), (0, 0, 0, 0), (-1, 0, 1, 1)):
        with pytest.raises(ValueError, match="inside"):
            tex.lock(rect)
    with pytest.raises(TypeError):
        tex.lock(5)
    lock = tex.lock()
    with pytest.raises(RuntimeError, match="not locked"):
        lock.__exit__(None, None, None)
    with lock, pytest.raises(RuntimeError, match="once"):
        lock.__enter__()
    with pytest.raises(RuntimeError, match="not locked"):
        lock.__exit__(None, None, None)
    with pytest.raises(RuntimeError, match="once"):
        lock.__enter__()
    tex.lock()  # never entered
    blank = type(lock)()
    with pytest.raises(RuntimeError):
        blank.__enter__()
    with pytest.raises(RuntimeError):
        blank.__exit__()


def test_lock_memory_outlives_everything(renderer: sdl3.Renderer) -> None:
    tex = renderer.create_texture(2, 2, access=STREAMING, format=RGBA32)
    with tex.lock() as view:
        flat = view.cast("B")
        storage: Any = view.obj
        with pytest.raises(BufferError):
            storage.extend(b"x")
        view.release()  # the user may release early
        with pytest.raises(BufferError):
            storage.clear()
    tex.close()
    sdl3.quit()
    del tex, view
    gc.collect()
    flat[:] = bytes(range(16))
    assert flat.tobytes() == bytes(range(16))


@pytest.mark.parametrize("how", ["texture", "renderer", "window", "quit"])
def test_close_during_lock(how: str) -> None:
    init_video()
    try:
        window = sdl3.Window("texture-v2027", SIZE, SIZE)
        ren = sdl3.Renderer(window, "software")
        tex = ren.create_texture(4, 4, access=STREAMING, format=RGBA32)
        pending = tex.lock()
        close: Callable[[], None] = {
            "texture": tex.close,
            "renderer": ren.close,
            "window": window.close,
            "quit": sdl3.quit,
        }[how]
        kept: Any = None
        with pytest.raises(ValueError, match="closed"), tex.lock() as view:
            kept = view[0:2]
            close()
            view.cast("B")[:] = bytes(range(64))
        assert kept.tobytes() == bytes(range(32))
        # An exception from the block is not replaced.
        with pytest.raises(KeyError), pending:
            raise KeyError
        use_after_close(tex)
        ren.close()
        window.close()
    finally:
        sdl3.quit()


def use_after_close(tex: Any) -> None:
    for name in ("format", "access", "blend_mode", "scale_mode", "color_mod", "alpha_mod"):
        with pytest.raises(ValueError, match="closed"):
            getattr(tex, name)
    for name, value in (
        ("blend_mode", 0),
        ("scale_mode", 0),
        ("color_mod", (1, 2, 3)),
        ("alpha_mod", 1),
    ):
        with pytest.raises(ValueError, match="closed"):
            setattr(tex, name, value)
    with pytest.raises(ValueError, match="closed"):
        tex.update(bytes(64))
    with pytest.raises(ValueError, match="closed"):
        tex.lock()


def test_numpy(renderer: sdl3.Renderer, frame: Any) -> None:
    np = pytest.importorskip("numpy")
    tex = renderer.create_texture(3, 2, access=STREAMING, format=RGBA32)
    rows = [[R, G, B], [W, K, R]]
    image = np.frombuffer(rgba(rows), np.uint8).reshape(2, 3, 4)
    wide = np.zeros((4, 6, 4), np.uint8)
    wide[::2, ::2] = image
    packed = np.ascontiguousarray(image).view(np.uint32)[..., 0]
    for source in (
        image,
        np.asfortranarray(image),
        wide[::2, ::2],  # strided
        np.ascontiguousarray(image[::-1, ::-1])[::-1, ::-1],  # negative strides
        packed,
    ):
        tex.update(bytes(24))
        tex.update(source)
        renderer.draw_texture(tex)
        assert frame(3, 2) == rows
    with pytest.raises(ValueError):
        tex.update(image.transpose(1, 0, 2))

    with tex.lock() as view:
        array = np.asarray(view)
        array[:] = image[::-1]
    renderer.draw_texture(tex)
    assert frame(3, 2) == rows[::-1]
    # The array outlives the lock; its memory is no longer the texture's.
    array[:] = 7
    renderer.draw_texture(tex)
    assert frame(3, 2) == rows[::-1]
    tex.close()
    sdl3.quit()
    assert int(array.sum()) == 7 * 24


def test_modulation(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(1, 1, format=RGBA32)
    tex.update(rgba([[W]]))
    tex.color_mod = (255, 128, 0)
    renderer.clear(0, 0, 0)
    renderer.draw_texture(tex)
    assert frame(1, 1) == [[(255, 128, 0)]]
    tex.color_mod = (255, 255, 255)
    tex.alpha_mod = 128
    renderer.clear(0, 0, 0)
    renderer.draw_texture(tex)
    ((pixel,),) = frame(1, 1)
    assert all(abs(value - 128) <= 1 for value in pixel)
    tex.blend_mode = BlendMode.NONE
    tex.alpha_mod = 255
    tex.update(bytes((10, 20, 30, 0)))
    renderer.draw_texture(tex)
    assert frame(1, 1) == [[(10, 20, 30)]]


def test_scale_mode_pixels(renderer: sdl3.Renderer, frame: Any) -> None:
    tex = renderer.create_texture(2, 1, format=RGBA32)
    tex.update(rgba([[K, W]]))
    tex.scale_mode = sdl3.SCALEMODE_NEAREST
    renderer.draw_texture(tex, w=8, h=1)
    assert frame(8, 1) == [[K] * 4 + [W] * 4]
    tex.scale_mode = sdl3.SCALEMODE_LINEAR
    renderer.draw_texture(tex, w=8, h=1)
    assert set(frame(8, 1)[0]) - {K, W}


@pytest.mark.parametrize(
    ("kwargs", "expected"),
    [
        ({}, [[R, G], [B, W]]),
        ({"flip": sdl3.FLIP_HORIZONTAL}, [[G, R], [W, B]]),
        ({"flip": sdl3.FLIP_VERTICAL}, [[B, W], [R, G]]),
        ({"flip": sdl3.FLIP_HORIZONTAL_AND_VERTICAL}, [[W, B], [G, R]]),
        ({"angle": 90}, [[B, R], [W, G]]),  # clockwise
        ({"angle": -270.0}, [[B, R], [W, G]]),
        ({"angle": 180}, [[W, B], [G, R]]),
        ({"angle": 360 * 10**9 + 90}, [[B, R], [W, G]]),
        ({"angle": 720}, [[R, G], [B, W]]),
        ({"angle": 90, "flip": sdl3.FLIP_HORIZONTAL}, [[W, G], [B, R]]),
    ],
)
def test_rotated_pixels(
    renderer: sdl3.Renderer, frame: Any, kwargs: dict[str, Any], expected: list[Any]
) -> None:
    tex = renderer.create_texture(2, 2, format=RGBA32)
    tex.scale_mode = sdl3.SCALEMODE_NEAREST
    tex.update(rgba(QUAD))
    renderer.clear(0, 0, 0)
    renderer.draw_texture_rotated(tex, x=4, y=3, **kwargs)
    pixels = frame(8, 8)
    assert [row[4:6] for row in pixels[3:5]] == expected
    assert sum(pixel != K for row in pixels for pixel in row) == 4


@pytest.mark.parametrize(
    "center", [(0, 0), [0.0, 0.0], {"x": 0, "y": 0}, Point(0, 0), FPoint(0.0, 0.0)]
)
def test_rotated_center(renderer: sdl3.Renderer, frame: Any, center: Any) -> None:
    tex = renderer.create_texture(2, 2, format=RGBA32)
    tex.scale_mode = sdl3.SCALEMODE_NEAREST
    tex.update(rgba(QUAD))
    renderer.clear(0, 0, 0)
    # Half a turn around the top-left corner moves it up and to the left.
    renderer.draw_texture_rotated(tex, 4, 4, angle=180, center=center)
    pixels = frame(8, 8)
    assert [row[2:4] for row in pixels[2:4]] == [[W, B], [G, R]]


@pytest.mark.parametrize("src", [(1, 0, 1, 2), {"x": 1, "y": 0, "w": 1, "h": 2}, FRect(1, 0, 1, 2)])
def test_rotated_src_and_size(renderer: sdl3.Renderer, frame: Any, src: Any) -> None:
    tex = renderer.create_texture(2, 2, format=RGBA32)
    tex.scale_mode = sdl3.SCALEMODE_NEAREST
    tex.update(rgba(QUAD))
    renderer.clear(0, 0, 0)
    renderer.draw_texture_rotated(tex, src=src, flip=sdl3.FLIP_VERTICAL)
    assert frame(2, 3) == [[W, K], [G, K], [K, K]]
    renderer.clear(0, 0, 0)
    renderer.draw_texture_rotated(tex, 0, 0, 2, 4, src, flip=sdl3.FLIP_VERTICAL)
    assert frame(3, 5) == [[W, W, K]] * 2 + [[G, G, K]] * 2 + [[K, K, K]]


def test_rotated_errors(renderer: sdl3.Renderer) -> None:
    draw: Any = renderer.draw_texture_rotated
    tex = renderer.create_texture(4, 4)
    nan, inf = float("nan"), float("inf")
    for kwargs in (
        {"angle": nan},
        {"angle": inf},
        {"x": nan},
        {"y": 1e300},
        {"w": inf},
        {"w": -1},
        {"h": -1},
        {"center": (nan, 0)},
        {"center": (1,)},
        {"src": (0, 0, nan, 1)},
        {"src": (0, 0, 1)},
        {"flip": 4},
        {"flip": -1},
    ):
        with pytest.raises(ValueError):
            draw(tex, **kwargs)
    for name, bad in (("angle", "x"), ("center", 5), ("src", 5), ("flip", 1.5), ("w", "x")):
        with pytest.raises(TypeError):
            draw(tex, **{name: bad})
    with pytest.raises(TypeError):
        draw(5)
    draw(tex, angle=1e300)
    draw(tex, src=(50, 50, 1, 1), angle=3)
    draw(tex, w=0, h=0, angle=3)
    renderer.present()
    with sdl3.Window("other", 8, 8) as window, sdl3.Renderer(window, "software") as other:
        foreign = other.create_texture(4, 4)
        with pytest.raises(ValueError, match="different Renderer"):
            draw(foreign)
    tex.close()
    with pytest.raises(ValueError, match="closed"):
        draw(tex)
    renderer.close()
    with pytest.raises(ValueError, match="destroyed"):
        draw(tex)


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
def test_threads(renderer: sdl3.Renderer) -> None:
    """Closing while other threads write must not crash (races matter without the GIL)."""
    textures = [renderer.create_texture(8, 8, access=STREAMING, format=RGBA32) for _ in range(40)]
    errors: list[BaseException] = []

    def write() -> None:
        try:
            for tex in textures:
                try:
                    tex.update(bytes(256))
                    with tex.lock() as view:
                        view[0, 0, 0] = 1
                except ValueError:
                    pass  # closed meanwhile
        except BaseException as exc:
            errors.append(exc)

    threads = [threading.Thread(target=write) for _ in range(4)]
    for thread in threads:
        thread.start()
    for tex in reversed(textures):
        tex.close()
    for thread in threads:
        thread.join()
    assert not errors
