"""sdl3.image: in-memory and stream loading, savers and animations (issue #57)."""

from __future__ import annotations

import gc
import os
import struct
from pathlib import Path
from typing import Any

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3

try:
    from sdl3 import image
except ImportError as exc:  # pragma: no cover - depends on build configuration
    pytest.skip(str(exc), allow_module_level=True)

TEXTURES = Path(__file__).parent.parent / "examples" / "assets" / "textures"
PNG = (TEXTURES / "checker.png").read_bytes()
JPG = (TEXTURES / "photo.jpg").read_bytes()
# Minimal headers: enough to be recognized as the format.
DISABLED = {
    "WEBP": b"RIFF\x0c\0\0\0WEBPVP8 \0\0\0\0",
    "AVIF": b"\0\0\0\x14ftypavif\0\0\0\0avif",
    "TIFF": b"II\x2a\0\x08\0\0\0\0\0",
    "JXL": b"\xff\x0a\0\0",
}


def make_gif(delays_cs: list[int]) -> bytes:
    """A 1x1 animated GIF alternating black and white, delays in 1/100 s."""
    out = b"GIF89a" + struct.pack("<HHBBB", 1, 1, 0x80, 0, 0) + b"\0\0\0\xff\xff\xff"
    for i, delay in enumerate(delays_cs):
        out += b"!\xf9\x04\x04" + struct.pack("<H", delay) + b"\0\0"
        out += b"," + struct.pack("<HHHHB", 0, 0, 1, 1, 0)
        # LZW, minimum code size 2: clear, pixel, end-of-information.
        out += b"\x02\x02" + (b"\x4c\x01" if i % 2 else b"\x44\x01") + b"\0"
    return out + b";"


def make_local_palette_gif() -> bytes:
    """Two 1x1 frames, each with its own zero-padded 256-color table."""
    table = b"\0\0\0\xff\xff\xff,,," + bytes(768 - 9)
    frame = b"," + struct.pack("<HHHHB", 0, 0, 1, 1, 0x87) + table + b"\x02\x02\x44\x01\0"
    return b"GIF89a" + struct.pack("<HHBBB", 1, 1, 0, 0, 0) + frame * 2 + b";"


def make_tga() -> bytes:
    """A 2x1 uncompressed 24-bit TGA."""
    header = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, 2, 1, 24, 0x20)
    return header + b"\0\0\xff" * 2


def size(surface: sdl3.Surface) -> tuple[int, int]:
    return surface.width, surface.height


@pytest.fixture
def renderer() -> Any:
    try:
        sdl3.init(sdl3.INIT_VIDEO)
        window = sdl3.Window("image", 32, 32)
        render = sdl3.Renderer(window)
    except sdl3.SdlError as exc:
        pytest.skip(f"no renderer: {exc}")
    with window, render:
        yield render
    sdl3.quit()


@pytest.mark.parametrize("wrap", [bytes, bytearray, memoryview])
@pytest.mark.parametrize("data", [PNG, JPG], ids=["png", "jpg"])
def test_load_bytes(wrap: Any, data: bytes) -> None:
    surface = image.load_bytes(wrap(data))
    assert min(size(surface)) > 0


def test_load_bytes_releases_buffer() -> None:
    data = bytearray(PNG)
    image.load_bytes(data)
    data.append(0)  # BufferError if the export leaked
    bad = bytearray(b"nope")
    with pytest.raises(sdl3.SdlError):
        image.load_bytes(bad)
    bad.append(0)


def test_type_hint() -> None:
    assert size(image.load_bytes(make_tga(), type="tga")) == (2, 1)
    assert size(image.load_bytes(data=make_tga(), type="TGA")) == (2, 1)
    with pytest.raises(sdl3.SdlError):
        image.load_bytes(make_tga())
    # Formats with a signature are detected whatever the hint says.
    assert image.load_bytes(JPG, type="png").width > 0


@pytest.mark.parametrize(
    "data",
    [b"x", b"garbage" * 100, PNG[:8], PNG[:40], JPG[:20], b"GIF89a", bytes(64)],
    ids=["1", "text", "png-magic", "png-cut", "jpg-cut", "gif-magic", "zeros"],
)
def test_bad_data(data: bytes) -> None:
    for load in (image.load_bytes, image.load_animation):
        with pytest.raises(sdl3.SdlError):
            load(data)
    with pytest.raises(sdl3.SdlError):
        image.load_bytes(data, type="tga")


@pytest.mark.parametrize("length", [6, 10, 13, 16, 19, 22])
def test_truncated_gif_does_not_crash(length: int, tmp_path: Path, renderer: Any) -> None:
    # SDL_image 3.4.10 overflows the stack on these without the binding's check.
    data = make_gif([1, 1])[:length]
    path = tmp_path / "cut.gif"
    path.write_bytes(data)
    calls = (
        lambda: image.load(path),
        lambda: image.load_bytes(data),
        lambda: image.load_io(sdl3.IOStream.from_bytes(data)),
        lambda: image.load_texture(renderer, path),
        lambda: image.load_texture_bytes(renderer, data),
        lambda: image.load_animation(data),
        lambda: image.load_animation(path),
    )
    for call in calls:
        with pytest.raises(sdl3.SdlError):
            call()


@pytest.mark.parametrize(("width", "height"), [(0, 1), (1, 0), (32001, 0), (0, 0)])
def test_empty_gif_frame_does_not_crash(width: int, height: int, tmp_path: Path) -> None:
    good = make_gif([1, 1])
    first = good.index(b",\0\0\0\0") + 5
    second = good.rindex(b",\0\0\0\0") + 5
    for where in (first, second):
        data = good[:where] + struct.pack("<HH", width, height) + good[where + 4 :]
        path = tmp_path / "empty-frame.gif"
        path.write_bytes(data)
        for source in (data, path):
            with pytest.raises(sdl3.SdlError, match="no width or height"):
                image.load_animation(source)
        if where == first:
            with pytest.raises(sdl3.SdlError, match="no width or height"):
                image.load_bytes(data)
            with pytest.raises(sdl3.SdlError, match="no width or height"):
                image.load(path)
        else:  # a still load never reaches the second frame
            assert size(image.load_bytes(data)) == size(image.load(path)) == (1, 1)


def test_empty_gif_frame_in_surplus_data(tmp_path: Path) -> None:
    # Data left over after a frame's pixels is scanned for further frames.
    good = make_gif([1])
    fake = b",\0\0\0\0\0\0\x01\0\0"
    data = good[:-2] + bytes([len(fake)]) + fake + b"\0;"
    path = tmp_path / "surplus.gif"
    path.write_bytes(data)
    for source in (data, path):
        with pytest.raises(sdl3.SdlError, match="no width or height"):
            image.load_animation(source)


def test_valid_gif_with_commas_and_zeros(tmp_path: Path) -> None:
    good = make_gif([1, 1])
    comment = b",,," + bytes(20)
    at = good.index(b"!\xf9")
    data = good[:at] + b"!\xfe" + bytes([len(comment)]) + comment + b"\0" + good[at:]
    path = tmp_path / "comment.gif"
    path.write_bytes(data)
    for source in (data, path):
        assert len(image.load_animation(source)) == 2
    assert size(image.load_bytes(data)) == (1, 1)
    assert size(image.load(path)) == (1, 1)


def test_empty_data(tmp_path: Path) -> None:
    empty = tmp_path / "empty"
    empty.write_bytes(b"")
    for load in (image.load_bytes, image.load_animation):
        with pytest.raises(ValueError, match="empty"):
            load(b"")
    with sdl3.IOStream.from_file(empty) as stream, pytest.raises(ValueError, match="empty"):
        image.load_io(stream)
    for path in (empty, tmp_path / "missing.png"):
        with pytest.raises(sdl3.SdlError):
            image.load(path)
        with pytest.raises(sdl3.SdlError):
            image.load_animation(path)


def test_argument_types() -> None:
    with pytest.raises(TypeError):
        image.load_bytes("checker.png")  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        image.load_io(PNG)  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        image.load_animation(1)  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        image.load_bytes(PNG, type=1)  # type: ignore[arg-type]


def test_load_io(tmp_path: Path) -> None:
    path = tmp_path / "offset.bin"
    path.write_bytes(b"head" + PNG)
    with sdl3.IOStream.from_file(path) as stream:
        stream.seek(4)
        surface = image.load_io(stream)
        assert surface.width > 0
        assert not stream.closed
        stream.seek(4)
        assert stream.read(4) == PNG[:4]
        stream.seek(0)
        with pytest.raises(sdl3.SdlError):
            image.load_io(stream)
        assert not stream.closed
    with pytest.raises(ValueError, match="closed"):
        image.load_io(stream)
    with pytest.raises(ValueError, match="closed"):
        image.load_animation(stream)
    assert size(image.load_io(sdl3.IOStream.from_bytes(make_tga()), "tga")) == (2, 1)


def test_load_texture_memory(renderer: Any) -> None:
    expected = size(image.load_bytes(PNG))
    stream = sdl3.IOStream.from_bytes(PNG)
    textures = (
        image.load_texture_bytes(renderer, PNG),
        image.load_texture_io(renderer=renderer, stream=stream),
    )
    for texture in textures:
        assert (texture.width, texture.height) == expected
        texture.close()
    assert not stream.closed
    stream.close()
    with pytest.raises(ValueError, match="closed"):
        image.load_texture_io(renderer, stream)
    with pytest.raises(ValueError, match="empty"):
        image.load_texture_bytes(renderer, b"")
    with pytest.raises(sdl3.SdlError):
        image.load_texture_bytes(renderer, b"garbage")
    renderer.close()
    with pytest.raises(ValueError, match="Renderer"):
        image.load_texture_bytes(renderer, PNG)
    with pytest.raises(ValueError, match="Renderer"):
        image.load_texture_io(renderer, sdl3.IOStream.from_bytes(PNG))


def test_animation_sources(tmp_path: Path) -> None:
    data = make_gif([5, 20, 30])
    path = tmp_path / "anim.gif"
    path.write_bytes(data)
    stream = sdl3.IOStream.from_bytes(data)
    for source in (path, str(path), data, bytearray(data), memoryview(data), stream):
        frames = image.load_animation(source)
        assert [delay for _, delay in frames] == [50, 200, 300]
        assert [size(frame) for frame, _ in frames] == [(1, 1)] * 3
        pixels = [bytes(memoryview(frame)) for frame, _ in frames]
        assert pixels[0] == pixels[2] != pixels[1]
    assert not stream.closed


def test_valid_gif_with_local_palettes(tmp_path: Path) -> None:
    data = make_local_palette_gif()
    path = tmp_path / "local.gif"
    path.write_bytes(data)
    for source in (data, path):
        assert len(image.load_animation(source)) == 2
    assert size(image.load_bytes(data)) == (1, 1)
    assert size(image.load(path)) == (1, 1)


@pytest.mark.parametrize("data", [PNG, JPG], ids=["png", "jpg"])
def test_still_image_is_one_frame(data: bytes) -> None:
    ((frame, delay),) = image.load_animation(data)
    assert size(frame) == size(image.load_bytes(data))
    assert delay == 0


def test_frames_die_with_quit() -> None:
    sdl3.init(0)
    frames = image.load_animation(make_gif([1, 1]))
    surface = image.load_bytes(PNG)
    first = frames[0][0]
    first.close()
    first.close()
    assert frames[1][0].width == 1
    sdl3.quit()
    for dead in (first, frames[1][0], surface):
        with pytest.raises(ValueError, match="closed"):
            _ = dead.width
    del frames, first, dead
    gc.collect()


def test_save_jpg(tmp_path: Path) -> None:
    source = image.load_bytes(PNG)
    sizes = []
    for quality in (0, 90, 100):
        out = tmp_path / f"q{quality}.jpg"
        image.save_jpg(source, out, quality=quality)
        assert out.read_bytes()[:2] == b"\xff\xd8"
        assert size(image.load(out)) == size(source)
        sizes.append(out.stat().st_size)
    assert sizes[0] < sizes[2]
    image.save_jpg(image.load_bytes(make_tga(), "tga"), str(tmp_path / "odd.jpg"))


@pytest.mark.parametrize("save", [image.save_jpg, image.save_webp])
def test_save_errors(save: Any, tmp_path: Path) -> None:
    source = image.load_bytes(PNG)
    out = tmp_path / "out.bin"
    for quality in (-1, 101):
        with pytest.raises(ValueError, match="quality"):
            save(source, out, quality=quality)
    source.close()
    with pytest.raises(ValueError, match="closed"):
        save(source, out)
    assert not out.exists()


@pytest.mark.parametrize("save", [image.save_png, image.save_jpg, image.save_webp])
def test_save_surface_argument(save: Any, tmp_path: Path) -> None:
    out = tmp_path / "out.bin"
    for wrong in ("bad", None, object()):
        with pytest.raises(TypeError, match="expected a Surface"):
            save(wrong, out)
    sdl3.init(0)
    closed, dead = image.load_bytes(PNG), image.load_bytes(PNG)
    closed.close()
    sdl3.quit()
    for surface in (closed, dead):
        with pytest.raises(ValueError, match="closed"):
            save(surface, out)
    assert not out.exists()


def test_texture_renderer_argument(renderer: Any) -> None:
    calls = (
        lambda target: image.load_texture(target, TEXTURES / "checker.png"),
        lambda target: image.load_texture_bytes(target, PNG),
        lambda target: image.load_texture_io(target, sdl3.IOStream.from_bytes(PNG)),
    )
    for call in calls:
        for wrong in ("bad", None, object()):
            with pytest.raises(TypeError, match="expected a Renderer"):
                call(wrong)
    for teardown in (renderer.close, sdl3.quit):
        teardown()
        for call in calls:
            with pytest.raises(ValueError, match="destroyed"):
                call(renderer)


def test_save_webp(tmp_path: Path) -> None:
    source = image.load_bytes(PNG)
    out = tmp_path / "out.webp"
    with pytest.raises(ValueError, match="quality"):
        image.save_webp(source, out, quality=float("nan"))
    error = None
    try:
        image.save_webp(source, out, quality=75.5)
    except sdl3.SdlError as exc:
        error = str(exc)
    if error is not None:
        assert "PYSDL3_IMAGE_WEBP" in error
        assert not out.exists()
        return
    assert size(image.load(out)) == size(source)
    assert size(image.load_animation(out)[0][0]) == size(source)


@pytest.mark.parametrize("name", list(DISABLED))
def test_disabled_codec_is_named(name: str, tmp_path: Path, renderer: Any) -> None:
    data = DISABLED[name]
    path = tmp_path / "file.bin"
    path.write_bytes(data)
    calls = (
        lambda: image.load_bytes(data),
        lambda: image.load_io(sdl3.IOStream.from_bytes(data)),
        lambda: image.load(path),
        lambda: image.load_texture(renderer, path),
        lambda: image.load_texture_bytes(renderer, data),
        lambda: image.load_animation(data),
        lambda: image.load_animation(path),
    )
    for call in calls:
        with pytest.raises(sdl3.SdlError) as info:
            call()
        # An enabled codec fails on this truncated data with its own message.
        if "Unsupported image format" in str(info.value):
            pytest.fail(f"unhelpful error: {info.value}")
