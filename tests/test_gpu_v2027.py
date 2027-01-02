# ruff: noqa: SIM117 - device, command buffer and pass blocks read better nested
"""sdl3.gpu: command buffers, passes, resources and fences.

Tests using a Device are skipped without a GPU backend. SDL's dummy video driver
has none, so the fixture then tries "offscreen", which opens no window.
"""

from __future__ import annotations

import base64
import gc
import os
import re
import struct
import threading
import zlib
from pathlib import Path
from typing import Any, Callable, Iterator

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import app, gpu, system
from sdl3.rect import Color, FColor

RGBA = gpu.GPU_TEXTUREFORMAT_R8G8B8A8_UNORM
COLOR = gpu.GPU_TEXTUREUSAGE_COLOR_TARGET
SAMPLER = gpu.GPU_TEXTUREUSAGE_SAMPLER
UPLOAD = gpu.GPU_TRANSFERBUFFERUSAGE_UPLOAD
DOWNLOAD = gpu.GPU_TRANSFERBUFFERUSAGE_DOWNLOAD
VERTEX = gpu.GPU_BUFFERUSAGE_VERTEX


def _spirv(data: str) -> bytes:
    return zlib.decompress(base64.b64decode(data))


# GLSL 450, compiled with glslangValidator -V -g0.

# layout(location=0) in vec2 pos;
# void main(){ gl_Position = vec4(pos, 0.0, 1.0); }
VERTEX_SHADER = _spirv(
    "eNpNUk1Lw0AUfElM0g9bW6tWq0iLR6F4UBFERRTqoYdKwasUDRKIaWkiiCd/m7/Ki+C83UnJhs3bnTdv5u0mnnsU"
    "ijhSl4rsix1tcYEIsMDE0Xg6Hmb56/D07ETzTfEMT3MbEpr1Gub7LE513cDcxPTwuIg/IPpglDk+tOuIb8nzJFo+"
    "Rcs8+lQ8IC7MzbM4j+cp0NDgToHHaT6NvyJbY3Ouzd0l8eI+zvJZ+hKtch5zH0myyvlAG/TStfa8mGcywrrQe0Cm"
    "6KeIBeYQc0qYS8wrYR4xPf8Ib/U5pFYHFVozMLdl63ewChD7mF3wQ3NGW7+Nd4U5HcfcV9nHAfY18qvGx95noVHj"
    "7IO3XurtkvsGMfVp0sehT9N8bzu0rxY1Xeq1yW1Rr83/oKhX7lap78D46Pi+0fo9emuv57g7l2cW4r9AfMQreneo"
    "/2j+Jr03i0kJ6xLTHiZQVu1dcrvsR3u4BV/9e7wDPec1XHvk/0HhQhz5B2HEMfs="
)

# layout(set=3,binding=0) uniform U { vec4 color; };
# layout(location=0) out vec4 o;
# void main(){ o = color; }
COLOR_SHADER = _spirv(
    "eNpdUE1rwlAQXJMm0RiNH9TeJDZHIXhQEaQFT3rwVvwBYi+FtoHaX9hf1YvgzMsgwcBmd2Zn9u17vpdHZg1rW9MG"
    "Vn1988AYuNDl7f5tX5x/34v5YsZ+13ynYy+F5gGZ8XX8+CbfQvSgIYfhqHxMNPuDIQBb1wboUV+qjpEPiBAo1j6n"
    "8rP8UT8Rt8UU+sY3XHl5zq7mzWt6eid3+NntZzaE03N932HWI1QhcoZ4gj5ye1V3zfBvykt+LdwSN9Y+kbRtzYyl"
    "JU7EPQJ3dA7fdCrc1a70p9Jy3hL387SH6bx/MAHyBv/UvX81nzNetHtf/KvenPiCE1fWsCs/bRRO"
)

# layout(set=2,binding=0) uniform sampler2D t;
# layout(location=0) out vec4 o;
# void main(){ o = texture(t, vec2(0.5)); }
SAMPLE_SHADER = _spirv(
    "eNpdUU0PwVAQ3LZapaiPhIhEiiMRB0QiOLq4OThLXBxw0F/oV7lIzGxXgpfs293Z6bx5r547yIs4EkkoDclWTVwg"
    "AizQvN3td+N7ehpPZxPOK+Ipj7MYnBwy43I8X4kXEFVwiEEclQdFkQc+8IF+c33MyL9ZXUZOeSZYxLvmiT1nvb++"
    "j6B2A7urc0/dsW6iCpATRAt8egnMa4I9VG+Zx6X1BcPaqIrGd+R3ffoOmBFy0fRKhkemx75sGM+PTY/ehugDfSdd"
    "mxFuH+vbZxhjDsw1v2K+nkB85BXQSP9FdsYBKO9RN4w6a3tbYi+4Xogjbx1oEf0="
)

# layout(local_size_x=4) in;
# layout(std430,set=0,binding=0) readonly buffer A { uint a[]; };
# layout(std430,set=1,binding=0) buffer B { uint b[]; };
# layout(set=2,binding=0) uniform U { uint factor; };
# void main(){ b[gl_GlobalInvocationID.x] = a[gl_GlobalInvocationID.x] * factor; }
COMPUTE_SHADER = _spirv(
    "eNptU11LAkEUve66an5mun7luplpD4X0UBFEgRGY4Fv0HKtRCKZQ0i/ol/Wregm6d+aMLZuzDDP3nnPP3Htn1rY6"
    "SaIYZShFh6RHkSz2EPsSah2O78f999VT//TsRPA82YonWIE5Dq9xnq/BbEHKR7TN/rjS0lgM0+bP4vWLDYeRcJzD"
    "WIrXG54SnUI+E2Bp2A4jcsbL/HE4X06C+WjxsZwGq9lyMboF1+V1AB0XcQGw6lrHJo/XB8Vz1F7GczBdLd807sM3"
    "ZJ2k4ul6hshVOnGnMtKjE+JLvu2IvY8+iF1QPSZqwi5H9N21/l8NNZzn/jtP11WDVjVydhVnG67UakHL25C7H4n3"
    "EW/B7iH3Os8Sey3Ft1W+sneZI7XsQcNjxPSvhd4lFR6nLcSI7xJ2OqSTgY707Qh2FrpVtnPQtaGXBzcHvTzepIlP"
    "qPeph/CLwBLIsxzKU/pcBq+yzknrVtT52id4A3sT62EvWAuYh1ixffhMTge4e2N3kdcxW1JLD5wu5jnfnYUYQv3f"
    "7HHU23dUXTvr/5HoCrol+A2ntoFTh3/AltS1i1qzwAyvCUy0GrgnHzzDacP/yZwE3lETfqPfwZ1nkd81V9MB94e7"
    "cEEx+gW7+i7z"
)


def _make_device() -> gpu.Device | None:
    try:
        return gpu.Device(debug=bool(os.environ.get("SDL3_TEST_GPU_DEBUG")))
    except sdl3.SdlError:
        return None


@pytest.fixture
def device() -> Iterator[gpu.Device]:
    sdl3.init(sdl3.INIT_VIDEO)
    dev = _make_device()
    if dev is None:
        sdl3.quit()
        system.set_hint("SDL_VIDEO_DRIVER", "offscreen", 2)
        try:
            sdl3.init(sdl3.INIT_VIDEO)
            dev = _make_device()
        except sdl3.SdlError:
            pass
    try:
        if dev is None:
            pytest.skip("no GPU backend available")
        if not dev.shader_formats & gpu.GPU_SHADERFORMAT_SPIRV:
            pytest.skip("these tests only have SPIR-V shaders")
        yield dev
    finally:
        if dev is not None:
            dev.close()
        sdl3.quit()
        system.reset_hint("SDL_VIDEO_DRIVER")


def _target(dev: gpu.Device, size: int = 8, usage: int = COLOR) -> gpu.Texture:
    return dev.create_texture(RGBA, usage, size, size)


def _finish(dev: gpu.Device, cmd: gpu.CommandBuffer) -> None:
    with cmd.submit_and_acquire_fence() as fence:
        dev.wait_for_fences([fence])
        assert dev.query_fence(fence)


def _read_texture(dev: gpu.Device, tex: gpu.Texture) -> bytes:
    size = tex.width * tex.height * 4
    out = dev.create_transfer_buffer(DOWNLOAD, size)
    cmd = dev.acquire_command_buffer()
    with cmd.begin_copy_pass() as copy:
        copy.download_from_texture(tex, out)
    _finish(dev, cmd)
    return out.read()


def _pipeline(dev: gpu.Device, fragment: bytes = COLOR_SHADER, **kwargs: Any) -> Any:
    spirv = gpu.GPU_SHADERFORMAT_SPIRV
    uniform = fragment is COLOR_SHADER
    with dev.create_shader(
        VERTEX_SHADER, spirv, gpu.GPUSHADERSTAGE_VERTEX
    ) as vert, dev.create_shader(
        fragment,
        spirv,
        gpu.GPUSHADERSTAGE_FRAGMENT,
        num_uniform_buffers=int(uniform),
        num_samplers=int(not uniform),
    ) as frag:
        options: dict[str, Any] = {
            "color_targets": [gpu.ColorTargetDescription(RGBA)],
            "vertex_buffers": [gpu.VertexBufferDescription(0, 8)],
            "vertex_attributes": [gpu.VertexAttribute(0, 0, gpu.GPU_VERTEXELEMENTFORMAT_FLOAT2)],
        }
        options.update(kwargs)
        return dev.create_graphics_pipeline(vert, frag, **options)


def _upload(dev: gpu.Device, usage: int, data: bytes) -> gpu.Buffer:
    buf = dev.create_buffer(usage, len(data))
    staging = dev.create_transfer_buffer(UPLOAD, len(data))
    staging.write(data)
    with dev.acquire_command_buffer() as cmd, cmd.begin_copy_pass() as copy:
        copy.upload_to_buffer(staging, buf)
    return buf


def _triangle(dev: gpu.Device) -> gpu.Buffer:
    # Covers the whole target.
    return _upload(dev, VERTEX, struct.pack("6f", -1, -1, 3, -1, -1, 3))


# ---- Without a device ----------------------------------------------------------


def test_names() -> None:
    assert gpu.Texture is not sdl3.Texture
    for name in gpu.__all__:
        assert hasattr(gpu, name), name
    assert not [n for n in dir(sdl3) if n.startswith(("Gpu", "_gpu_constants"))]


def test_stub_lists_the_runtime_names() -> None:
    stub = Path(gpu.__file__).with_suffix(".pyi").read_text(encoding="utf-8")
    declared = set(re.findall(r"^(?:class |def )?([A-Za-z]\w+)(?=\(|:)", stub, re.M))
    assert set(gpu.__all__) == declared
    for name in gpu.__all__:
        cls = getattr(gpu, name)
        if not isinstance(cls, type) or issubclass(cls, tuple):
            continue
        body = re.search(rf"^class {name}:\n((?: .*\n|\n)+)", stub, re.M)
        assert body is not None, name
        methods = set(re.findall(r"^    def (\w+)", body.group(1), re.M)) - {"__init__"}
        public = {m for m in vars(cls) if not m.startswith("_")} | {"__enter__", "__exit__"}
        assert methods == public, name


@pytest.mark.parametrize(
    "name",
    [
        "Buffer",
        "CommandBuffer",
        "ComputePass",
        "ComputePipeline",
        "CopyPass",
        "Fence",
        "GraphicsPipeline",
        "RenderPass",
        "Sampler",
        "Texture",
        "TransferBuffer",
    ],
)
def test_resources_need_a_device(name: str) -> None:
    with pytest.raises(TypeError, match="directly"):
        getattr(gpu, name)()


# ---- Resources -------------------------------------------------------------------


def test_resource_properties_and_close(device: gpu.Device) -> None:
    tex = device.create_texture(RGBA, COLOR | SAMPLER, 16, 8, num_levels=3)
    assert (tex.width, tex.height, tex.format, tex.num_levels) == (16, 8, RGBA, 3)
    assert (tex.type, tex.layer_count_or_depth) == (gpu.GPU_TEXTURETYPE_2D, 1)
    assert tex.sample_count == gpu.GPU_SAMPLECOUNT_1
    assert tex.usage == COLOR | SAMPLER
    buf = device.create_buffer(VERTEX, 64)
    assert (buf.size, buf.usage) == (64, VERTEX)
    sampler = device.create_sampler(min_filter=gpu.GPU_FILTER_LINEAR)
    for obj in (tex, buf, sampler):
        assert "open" in repr(obj)
        obj.close()
        obj.close()
        assert "closed" in repr(obj)
        with pytest.raises(ValueError, match="closed"):
            obj.__enter__()


def test_creation_errors(device: gpu.Device) -> None:
    with pytest.raises(ValueError, match="format"):
        device.create_texture(0, COLOR, 8, 8)
    with pytest.raises(ValueError, match="usage"):
        device.create_texture(RGBA, 0, 8, 8)
    with pytest.raises(ValueError, match="dimensions"):
        device.create_texture(RGBA, COLOR, 0, 8)
    with pytest.raises(ValueError, match="level"):
        device.create_texture(RGBA, COLOR, 8, 8, num_levels=9)
    with pytest.raises(ValueError, match="at least 4"):
        device.create_buffer(VERTEX, 0)
    with pytest.raises(ValueError, match="usage"):
        device.create_buffer(1 << 20, 16)
    with pytest.raises((OverflowError, ValueError)):
        device.create_buffer(VERTEX, -1)
    with pytest.raises(ValueError, match="filter"):
        device.create_sampler(min_filter=7)
    with pytest.raises(ValueError, match="stage"):
        device.create_shader(b"abc", gpu.GPU_SHADERFORMAT_SPIRV, 5)
    with pytest.raises(ValueError, match="slot"):
        _pipeline(device, vertex_attributes=[gpu.VertexAttribute(0, 3, 1)])
    with pytest.raises(TypeError):
        _pipeline(device, color_targets=[RGBA])


def test_supports_texture_format(device: gpu.Device) -> None:
    assert device.supports_texture_format(RGBA, gpu.GPU_TEXTURETYPE_2D, COLOR) is True
    with pytest.raises(ValueError, match="format"):
        device.supports_texture_format(9999, gpu.GPU_TEXTURETYPE_2D, COLOR)


def test_transfer_buffer(device: gpu.Device) -> None:
    up = device.create_transfer_buffer(UPLOAD, 8)
    up.write(b"12345678")
    up.write(b"ab", offset=6, cycle=True)
    for data, offset in ((b"123456789", 0), (b"1", 8), (b"", 9)):
        with pytest.raises(ValueError, match="fit"):
            up.write(data, offset)
    with pytest.raises(ValueError, match="download"):
        up.read()
    down = device.create_transfer_buffer(DOWNLOAD, 8)
    assert len(down.read()) == 8
    assert len(down.read(6)) == 2
    assert down.read(8) == b""
    for args in ((9,), (0, 9), (4, 5)):
        with pytest.raises(ValueError, match="outside"):
            down.read(*args)
    with pytest.raises(ValueError, match="upload"):
        down.write(b"1")
    down.close()
    with pytest.raises(ValueError, match="closed"):
        down.read()


# ---- Results read back from the GPU -----------------------------------------------


def test_copy_round_trip(device: gpu.Device) -> None:
    data = bytes(range(64))
    staging = device.create_transfer_buffer(UPLOAD, 64)
    staging.write(data)
    a = device.create_buffer(VERTEX, 64)
    b = device.create_buffer(VERTEX, 64)
    tex = _target(device, 4, SAMPLER)
    tex2 = _target(device, 4, SAMPLER)
    out = device.create_transfer_buffer(DOWNLOAD, 64)
    pixels = device.create_transfer_buffer(DOWNLOAD, 64)
    corner = device.create_transfer_buffer(DOWNLOAD, 32)
    cmd = device.acquire_command_buffer()
    with cmd.begin_copy_pass() as copy:
        copy.upload_to_buffer(staging, a)
        copy.copy_buffer_to_buffer(a, b, 32, source_offset=32)
        copy.copy_buffer_to_buffer(a, b, destination_offset=32)
        copy.download_from_buffer(b, out)
        copy.upload_to_texture(staging, tex)
        copy.copy_texture_to_texture(tex, tex2)
        copy.download_from_texture(tex2, pixels)
        # 2x2 texels with a row pitch of 4: ends 8 bytes into the second row.
        copy.download_from_texture(tex2, corner, x=2, y=2, pixels_per_row=4, offset=8)
    _finish(device, cmd)
    assert out.read() == data[32:] + data[:32]
    assert pixels.read() == data
    assert corner.read(8, 8) == data[40:48]
    assert corner.read(24, 8) == data[56:64]


def test_clear_and_draw(device: gpu.Device) -> None:
    target = _target(device)
    with device.acquire_command_buffer() as cmd:
        with cmd.begin_render_pass([gpu.ColorTargetInfo(target, (1.0, 0.0, 0.0, 1.0))]):
            pass
    assert _read_texture(device, target) == b"\xff\0\0\xff" * 64

    vertices = _triangle(device)
    indices = _upload(device, gpu.GPU_BUFFERUSAGE_INDEX, struct.pack("4H", 0, 1, 2, 0))
    indirect = _upload(device, gpu.GPU_BUFFERUSAGE_INDIRECT, struct.pack("4I", 3, 1, 0, 0))
    pipeline = _pipeline(device)
    for mode in ("plain", "indexed", "indirect"):
        with device.acquire_command_buffer() as cmd:
            cmd.push_fragment_uniform_data(0, struct.pack("4f", 0, 1, 0, 1))
            with cmd.begin_render_pass([gpu.ColorTargetInfo(target)]) as rp:
                rp.bind_graphics_pipeline(pipeline)
                rp.bind_vertex_buffers(0, [(vertices, 0)])
                rp.set_viewport(0, 0, 8, 8)
                rp.set_scissor(0, 0, 8, 4)
                rp.set_blend_constants(0, 0, 0, 0)
                rp.set_stencil_reference(1)
                if mode == "plain":
                    rp.draw_primitives(3)
                elif mode == "indexed":
                    rp.bind_index_buffer(indices, gpu.GPU_INDEXELEMENTSIZE_16BIT)
                    rp.draw_indexed_primitives(3)
                else:
                    rp.draw_primitives_indirect(indirect)
        assert _read_texture(device, target) == b"\0\xff\0\xff" * 32 + b"\0" * 128, mode


def test_sample_texture_with_mipmaps(device: gpu.Device) -> None:
    source = device.create_texture(RGBA, COLOR | SAMPLER, 8, 8, num_levels=2)
    target = _target(device)
    vertices = _triangle(device)
    pipeline = _pipeline(device, SAMPLE_SHADER)
    sampler = device.create_sampler(min_lod=1.0)
    with device.acquire_command_buffer() as cmd:
        with cmd.begin_render_pass([gpu.ColorTargetInfo(source, (0.0, 0.0, 1.0, 1.0))]):
            pass
        cmd.generate_mipmaps(source)
        with cmd.begin_render_pass([gpu.ColorTargetInfo(target)]) as rp:
            rp.bind_graphics_pipeline(pipeline)
            rp.bind_vertex_buffers(0, [vertices])
            with pytest.raises(ValueError, match="not bound"):
                rp.draw_primitives(3)
            rp.bind_fragment_samplers(0, [(source, sampler)])
            rp.draw_primitives(3)
    assert _read_texture(device, target) == b"\0\0\xff\xff" * 64


def test_clear_color_forms(device: gpu.Device) -> None:
    target = _target(device)
    for color in (
        Color(255, 128, 0),
        FColor(1.0, 128 / 255, 0.0),
        (1.0, 128 / 255, 0.0),
        [1.0, 128 / 255, 0.0, 1.0],
        {"r": 1.0, "g": 128 / 255, "b": 0.0},
    ):
        with device.acquire_command_buffer() as cmd:
            cmd.begin_render_pass([gpu.ColorTargetInfo(target, color)]).end()
        assert _read_texture(device, target) == b"\xff\x80\x00\xff" * 64
    with device.acquire_command_buffer() as cmd:
        for bad in ((1.0, 0.0), {"r": 1.0}, Color(300, 0, 0)):
            with pytest.raises(ValueError, match="color"):
                cmd.begin_render_pass([gpu.ColorTargetInfo(target, bad)])


def test_depth_and_multisample_resolve(device: gpu.Device) -> None:
    depth_format = gpu.GPU_TEXTUREFORMAT_D16_UNORM
    samples = gpu.GPU_SAMPLECOUNT_4
    color = device.create_texture(RGBA, COLOR, 8, 8, sample_count=samples)
    depth = device.create_texture(
        depth_format, gpu.GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, 8, 8, sample_count=samples
    )
    target = _target(device)
    pipeline = _pipeline(
        device,
        depth_stencil_state=gpu.DepthStencilState(gpu.GPU_COMPAREOP_LESS),
        depth_stencil_format=depth_format,
        sample_count=samples,
        rasterizer_state=gpu.RasterizerState(),
    )
    vertices = _triangle(device)
    info = gpu.ColorTargetInfo(color, store_op=gpu.GPU_STOREOP_RESOLVE, resolve_texture=target)
    # The triangle has depth 0, which passes LESS only against a clear depth of 1.
    for clear, pixel in ((1.0, b"\xff\xff\xff\xff"), (0.0, b"\0\0\0\0")):
        with device.acquire_command_buffer() as cmd:
            cmd.push_fragment_uniform_data(0, struct.pack("4f", 1, 1, 1, 1))
            with cmd.begin_render_pass([info], gpu.DepthStencilTargetInfo(depth, clear)) as rp:
                rp.bind_graphics_pipeline(pipeline)
                rp.bind_vertex_buffers(0, [vertices])
                rp.draw_primitives(3)
        assert _read_texture(device, target) == pixel * 64


def _compute_pipeline(dev: gpu.Device) -> gpu.ComputePipeline:
    return dev.create_compute_pipeline(
        COMPUTE_SHADER,
        gpu.GPU_SHADERFORMAT_SPIRV,
        num_readonly_storage_buffers=1,
        num_readwrite_storage_buffers=1,
        num_uniform_buffers=1,
        threadcount_x=4,
    )


def test_compute(device: gpu.Device) -> None:
    source = _upload(device, gpu.GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, struct.pack("8I", *range(8)))
    groups = _upload(device, gpu.GPU_BUFFERUSAGE_INDIRECT, struct.pack("3I", 2, 1, 1))
    result = device.create_buffer(gpu.GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE, 32)
    pipeline = _compute_pipeline(device)
    for indirect in (False, True):
        out = device.create_transfer_buffer(DOWNLOAD, 32)
        factor = 5 + indirect
        cmd = device.acquire_command_buffer()
        cmd.push_compute_uniform_data(0, struct.pack("4I", factor, 0, 0, 0))
        with cmd.begin_compute_pass(storage_buffers=[(result, True)]) as cp:
            with pytest.raises(ValueError, match="pipeline"):
                cp.dispatch(1)
            cp.bind_compute_pipeline(pipeline)
            with pytest.raises(ValueError, match="not bound"):
                cp.dispatch(1)
            cp.bind_storage_buffers(0, [source])
            if indirect:
                with pytest.raises(ValueError, match="outside"):
                    cp.dispatch_indirect(groups, 4)
                cp.dispatch_indirect(groups)
            else:
                cp.dispatch(2)
        with cmd.begin_copy_pass() as copy:
            copy.download_from_buffer(result, out)
        _finish(device, cmd)
        assert struct.unpack("8I", out.read()) == tuple(i * factor for i in range(8))


def test_compute_pass_must_cover_pipeline_outputs(device: gpu.Device) -> None:
    pipeline = _compute_pipeline(device)
    with device.acquire_command_buffer() as cmd, cmd.begin_compute_pass() as cp:
        with pytest.raises(ValueError, match="begin_compute_pass"):
            cp.bind_compute_pipeline(pipeline)


# ---- Command buffer states ------------------------------------------------------------


@pytest.mark.parametrize("end", ["submit", "submit_and_acquire_fence", "cancel"])
def test_command_buffer_unusable_after_end(device: gpu.Device, end: str) -> None:
    target = _target(device)
    cmd = device.acquire_command_buffer()
    assert "recording" in repr(cmd)
    getattr(cmd, end)()
    actions: list[Callable[[], object]] = [
        cmd.submit,
        cmd.submit_and_acquire_fence,
        cmd.cancel,
        cmd.begin_copy_pass,
        cmd.begin_compute_pass,
        cmd.__enter__,
        lambda: cmd.begin_render_pass([gpu.ColorTargetInfo(target)]),
        lambda: cmd.push_vertex_uniform_data(0, b"1234"),
    ]
    for action in actions:
        with pytest.raises(ValueError, match="cancelled" if end == "cancel" else "submitted"):
            action()
    assert "recording" not in repr(cmd)


def test_open_pass_blocks_submit_and_other_passes(device: gpu.Device) -> None:
    cmd = device.acquire_command_buffer()
    copy = cmd.begin_copy_pass()
    for action in (cmd.submit, cmd.submit_and_acquire_fence, cmd.begin_compute_pass):
        with pytest.raises(ValueError, match="pass is still in progress"):
            action()
    copy.end()
    copy.end()
    with pytest.raises(ValueError, match="ended"):
        copy.__enter__()
    cmd.submit()


def test_cancel_ends_an_open_pass(device: gpu.Device) -> None:
    cmd = device.acquire_command_buffer()
    copy = cmd.begin_copy_pass()
    cmd.cancel()
    assert "ended" in repr(copy)
    copy.end()


def test_pass_ends_when_the_block_raises(device: gpu.Device) -> None:
    target = _target(device)
    cmd = device.acquire_command_buffer()
    for begin in (
        cmd.begin_copy_pass,
        cmd.begin_compute_pass,
        lambda: cmd.begin_render_pass([gpu.ColorTargetInfo(target)]),
    ):
        with pytest.raises(KeyError), begin() as current:
            raise KeyError
        assert "ended" in repr(current)
    cmd.submit()


def test_command_buffer_context_manager(device: gpu.Device) -> None:
    with device.acquire_command_buffer() as cmd:
        pass
    assert "submitted" in repr(cmd)
    with pytest.raises(KeyError), device.acquire_command_buffer() as cmd, cmd.begin_copy_pass():
        raise KeyError
    assert "cancelled" in repr(cmd)
    with device.acquire_command_buffer() as cmd:
        cmd.cancel()
    with pytest.raises(ValueError, match="still in progress"):
        with device.acquire_command_buffer() as cmd:
            left_open = cmd.begin_copy_pass()
    assert "ended" in repr(left_open)


def test_abandoned_passes_and_command_buffers(device: gpu.Device) -> None:
    for _ in range(20):
        device.acquire_command_buffer().begin_copy_pass()
    cmd = device.acquire_command_buffer()
    cmd.begin_copy_pass()  # dropped at once, which ends it
    gc.collect()
    cmd.submit()
    device.wait_for_idle()


def test_wrong_thread(device: gpu.Device) -> None:
    cmd = device.acquire_command_buffer()
    copy = cmd.begin_copy_pass()
    errors: list[str] = []

    def work() -> None:
        for action in (cmd.submit, cmd.cancel, copy.end):
            try:
                action()
            except RuntimeError as exc:
                errors.append(str(exc))

    thread = threading.Thread(target=work)
    thread.start()
    thread.join()
    assert len(errors) == 3
    copy.end()
    cmd.submit()


# ---- Pass validation -------------------------------------------------------------------


def test_render_pass_errors(device: gpu.Device) -> None:
    target = _target(device)
    sampled = _target(device, usage=SAMPLER)
    buf = device.create_buffer(gpu.GPU_BUFFERUSAGE_INDEX, 16)
    info = gpu.ColorTargetInfo
    cmd = device.acquire_command_buffer()
    bad: list[tuple[Any, str]] = [
        ([], "at least one"),
        ([info(target)] * 9, "at most 8"),
        ([info(sampled)], "usage"),
        ([info(target, mip_level=1)], "mip level"),
        ([info(target, layer_or_depth_plane=1)], "layer"),
        ([info(target, load_op=99)], "load op"),
        ([info(target, load_op=gpu.GPU_LOADOP_LOAD, cycle=True)], "cycle"),
        ([info(target, store_op=gpu.GPU_STOREOP_RESOLVE)], "resolve_texture"),
        ([info(target, resolve_texture=target)], "resolve_texture"),
    ]
    for targets, message in bad:
        with pytest.raises(ValueError, match=message):
            cmd.begin_render_pass(targets)
    for wrong in ([target], [info(buf)], 3):  # type: ignore[arg-type]
        with pytest.raises(TypeError):
            cmd.begin_render_pass(wrong)  # type: ignore[arg-type]
    with cmd.begin_render_pass([info(target)]) as rp:
        with pytest.raises(ValueError, match="pipeline"):
            rp.draw_primitives(3)
        rp.bind_graphics_pipeline(_pipeline(device))
        with pytest.raises(ValueError, match="vertex buffer"):
            rp.draw_primitives(3)
        with pytest.raises(ValueError, match="usage"):
            rp.bind_vertex_buffers(0, [buf])
        with pytest.raises(ValueError, match="slots"):
            rp.bind_vertex_buffers(16, [buf])
        with pytest.raises(ValueError, match="slots"):
            rp.bind_fragment_samplers(2**32 - 1, [(sampled, device.create_sampler())])
        with pytest.raises(ValueError, match="aligned"):
            rp.bind_index_buffer(buf, gpu.GPU_INDEXELEMENTSIZE_16BIT, 1)
        with pytest.raises(ValueError, match="outside"):
            rp.set_scissor(0, 0, 9, 8)
        with pytest.raises(ValueError, match="viewport"):
            rp.set_viewport(0, 0, float("nan"), 8)
        with pytest.raises(ValueError, match="255"):
            rp.set_stencil_reference(256)
        rp.bind_vertex_buffers(0, [_make_vertex_buffer(device)])
        with pytest.raises(ValueError, match="index buffer"):
            rp.draw_indexed_primitives(3)
    with pytest.raises(ValueError, match="ended"):
        rp.draw_primitives(3)
    for slot, data in ((4, b"1234"), (0, b""), (0, bytes(32769))):
        with pytest.raises(ValueError, match="uniform"):
            cmd.push_vertex_uniform_data(slot, data)
    cmd.cancel()


def _make_vertex_buffer(dev: gpu.Device) -> gpu.Buffer:
    return dev.create_buffer(VERTEX, 64)


def test_copy_pass_errors(device: gpu.Device) -> None:
    up = device.create_transfer_buffer(UPLOAD, 64)
    down = device.create_transfer_buffer(DOWNLOAD, 64)
    buf = device.create_buffer(VERTEX, 64)
    tex = _target(device, 4, SAMPLER)
    other = device.create_texture(gpu.GPU_TEXTUREFORMAT_R8_UNORM, SAMPLER, 4, 4)
    with device.acquire_command_buffer() as cmd, cmd.begin_copy_pass() as copy:
        bad: list[tuple[Callable[[], None], str]] = [
            (lambda: copy.upload_to_buffer(down, buf), "upload Transfer"),
            (lambda: copy.upload_to_buffer(up, buf, 65), "range"),
            (lambda: copy.upload_to_buffer(up, buf, 0), "range"),
            (lambda: copy.upload_to_buffer(up, buf, source_offset=64), "range"),
            (lambda: copy.upload_to_buffer(up, buf, 2**32 - 1, source_offset=2), "too large"),
            (lambda: copy.download_from_buffer(buf, up), "download Transfer"),
            (lambda: copy.copy_buffer_to_buffer(buf, buf, 32, destination_offset=16), "overlap"),
            (lambda: copy.upload_to_texture(up, tex, offset=4), "does not fit"),
            (lambda: copy.upload_to_texture(up, tex, x=4), "outside"),
            (lambda: copy.upload_to_texture(up, tex, x=1, w=4), "outside"),
            (lambda: copy.upload_to_texture(up, tex, mip_level=1), "mip level"),
            (lambda: copy.upload_to_texture(up, tex, layer=1), "layer"),
            (lambda: copy.upload_to_texture(up, tex, pixels_per_row=3), "pixels_per_row"),
            (lambda: copy.upload_to_texture(up, tex, pixels_per_row=5), "does not fit"),
            (lambda: copy.upload_to_texture(up, tex, pixels_per_row=2**32 - 1), "does not fit"),
            (lambda: copy.download_from_texture(tex, up), "download Transfer"),
            (lambda: copy.copy_texture_to_texture(tex, other), "same format"),
            (lambda: copy.copy_texture_to_texture(tex, tex), "within one"),
        ]
        for action, message in bad:
            with pytest.raises(ValueError, match=message):
                action()
        copy.copy_buffer_to_buffer(buf, buf, 32, destination_offset=32)
        copy.upload_to_texture(up, tex, rows_per_layer=2**32 - 1)


def test_resources_of_another_device(device: gpu.Device) -> None:
    with gpu.Device() as other:
        foreign = other.create_buffer(VERTEX, 64)
        fence = other.acquire_command_buffer().submit_and_acquire_fence()
        mine = device.create_buffer(VERTEX, 64)
        with device.acquire_command_buffer() as cmd, cmd.begin_copy_pass() as copy:
            with pytest.raises(ValueError, match="different Device"):
                copy.copy_buffer_to_buffer(mine, foreign)
        with pytest.raises(ValueError, match="different Device"):
            device.wait_for_fences([fence])


def test_target_mip_level_limits_scissor(device: gpu.Device) -> None:
    target = device.create_texture(RGBA, COLOR, 8, 8, num_levels=2)
    with device.acquire_command_buffer() as cmd:
        with cmd.begin_render_pass([gpu.ColorTargetInfo(target, mip_level=1)]) as rp:
            rp.set_scissor(0, 0, 4, 4)
            with pytest.raises(ValueError, match="outside"):
                rp.set_scissor(0, 0, 8, 8)


def test_resources_closed_while_bound(device: gpu.Device) -> None:
    source = _target(device, usage=COLOR | SAMPLER)
    target = _target(device)
    vertices = _triangle(device)
    sampler = device.create_sampler()
    pipeline = _pipeline(device, SAMPLE_SHADER)
    for _ in range(2):
        cmd = device.acquire_command_buffer()
        cmd.begin_render_pass([gpu.ColorTargetInfo(source, (0.0, 0.0, 1.0, 1.0))]).end()
        cmd.submit()
    cmd = device.acquire_command_buffer()
    out = device.create_transfer_buffer(DOWNLOAD, 256)
    with cmd.begin_render_pass([gpu.ColorTargetInfo(target)]) as rp:
        # The pass keeps a temporary pipeline alive, also once it is replaced.
        rp.bind_graphics_pipeline(_pipeline(device, SAMPLE_SHADER))
        rp.bind_vertex_buffers(0, [vertices])
        rp.bind_fragment_samplers(0, [(source, sampler)])
        vertices.close()
        source.close()
        sampler.close()
        # Another submit makes SDL destroy whatever it considers unused.
        device.acquire_command_buffer().submit()
        gc.collect()
        rp.draw_primitives(3)
        rp.bind_graphics_pipeline(pipeline)
        rp.draw_primitives(3)
        pipeline.close()
        with pytest.raises(ValueError, match="bound pipeline is closed"):
            rp.draw_primitives(3)
    with cmd.begin_copy_pass() as copy:
        copy.download_from_texture(target, out)
        target.close()
    _finish(device, cmd)
    assert out.read() == b"\0\0\xff\xff" * 64


# ---- Fences and lifetime ------------------------------------------------------------------


def test_fences(device: gpu.Device) -> None:
    fences = [device.acquire_command_buffer().submit_and_acquire_fence() for _ in range(3)]
    device.wait_for_fences(fences, wait_all=False)
    device.wait_for_fences(iter(fences))
    assert all(device.query_fence(f) for f in fences)
    device.wait_for_fences([])
    fences[0].close()
    fences[0].close()
    with pytest.raises(ValueError, match="closed"):
        device.query_fence(fences[0])
    with pytest.raises(ValueError, match="closed"):
        device.wait_for_fences(fences)
    with pytest.raises(TypeError):
        device.wait_for_fences([device])  # type: ignore[list-item]


def test_discarded_fences_are_recycled_safely(device: gpu.Device) -> None:
    target = _target(device, 256)
    for _ in range(200):
        cmd = device.acquire_command_buffer()
        cmd.begin_render_pass([gpu.ColorTargetInfo(target)]).end()
        cmd.submit_and_acquire_fence()
    _finish(device, device.acquire_command_buffer())


def test_resource_outlives_device_reference(device: gpu.Device) -> None:
    assert device.driver  # a backend exists
    other = gpu.Device()
    buf = other.create_transfer_buffer(DOWNLOAD, 16)
    del other
    gc.collect()
    assert len(buf.read()) == 16


@pytest.mark.parametrize("how", ["close", "init", "quit"])
def test_device_teardown_closes_everything(device: gpu.Device, how: str) -> None:
    target = _target(device)
    down = device.create_transfer_buffer(DOWNLOAD, 16)
    sampler = device.create_sampler()
    pipeline = _pipeline(device)
    fence = device.acquire_command_buffer().submit_and_acquire_fence()
    cmd = device.acquire_command_buffer()
    rp = cmd.begin_render_pass([gpu.ColorTargetInfo(target)])
    if how == "close":
        device.close()
    elif how == "init":
        device.__init__()  # type: ignore[misc]
    else:
        sdl3.quit()
    for obj in (target, down, sampler, pipeline, fence):
        assert "closed" in repr(obj)
        obj.close()
    assert "ended" in repr(rp)
    rp.end()
    with pytest.raises(ValueError, match="ended"):
        rp.draw_primitives(3)
    with pytest.raises(ValueError, match="closed"):
        cmd.submit()
    with pytest.raises(ValueError, match="closed"):
        down.read()
    if how == "init":
        assert device.create_sampler()
        return
    for action in (
        device.wait_for_idle,
        device.acquire_command_buffer,
        device.create_sampler,
        lambda: device.query_fence(fence),
    ):
        with pytest.raises(ValueError, match="closed"):
            action()


def test_quit_subsystem_keeps_an_open_device_usable(
    device: gpu.Device, window: sdl3.Window
) -> None:
    sdl3.quit_subsystem(sdl3.INIT_VIDEO)
    with device.acquire_command_buffer() as cmd:
        assert cmd.wait_and_acquire_swapchain_texture(window) is not None
    device.wait_for_idle()
    device.close()
    assert not sdl3.was_init(sdl3.INIT_VIDEO)


def test_app_run_closes_devices(device: gpu.Device) -> None:
    other: list[gpu.Device] = []
    buffers: list[gpu.Buffer] = []

    def init(*_args: object) -> int:
        other.append(gpu.Device())
        buffers.append(other[0].create_buffer(VERTEX, 64))
        return app.APP_SUCCESS

    app.run(init=init)
    assert "closed" in repr(buffers[0])
    for dev in (device, other[0]):
        with pytest.raises(ValueError, match="closed"):
            dev.wait_for_idle()


@pytest.mark.parametrize("quit_sdl", [False, True])
def test_close_while_other_threads_wait(device: gpu.Device, quit_sdl: bool) -> None:
    started = threading.Barrier(4)
    unexpected: list[BaseException] = []

    def work() -> None:
        started.wait()
        try:
            while True:
                fence = device.acquire_command_buffer().submit_and_acquire_fence()
                device.wait_for_fences([fence])
                device.wait_for_idle()
        except ValueError:
            pass
        except BaseException as exc:
            unexpected.append(exc)

    threads = [threading.Thread(target=work) for _ in range(3)]
    for thread in threads:
        thread.start()
    started.wait()
    device.wait_for_idle()
    if quit_sdl:
        sdl3.quit()
    else:
        device.close()
    for thread in threads:
        thread.join(30)
        assert not thread.is_alive()
    assert not unexpected


# ---- Swapchain -----------------------------------------------------------------------------


@pytest.fixture
def window(device: gpu.Device) -> Iterator[sdl3.Window]:
    win = sdl3.Window("gpu", 32, 32)
    try:
        device.claim_window(win)
    except sdl3.SdlError as exc:
        pytest.skip(f"cannot present to a window: {exc}")
    yield win
    win.close()


def test_present(device: gpu.Device, window: sdl3.Window) -> None:
    for _ in range(5):
        with device.acquire_command_buffer() as cmd:
            tex = cmd.wait_and_acquire_swapchain_texture(window)
            assert tex is not None
            assert (tex.width, tex.height) == (32, 32)
            assert tex.format == device.swapchain_format(window)
            with cmd.begin_render_pass([gpu.ColorTargetInfo(tex)]):
                pass
        assert "closed" in repr(tex)
    with pytest.raises(ValueError, match="no longer valid"):
        with device.acquire_command_buffer() as cmd:
            cmd.begin_render_pass([gpu.ColorTargetInfo(tex)])


def test_swapchain_rules(device: gpu.Device, window: sdl3.Window) -> None:
    cmd = device.acquire_command_buffer()
    tex = cmd.wait_and_acquire_swapchain_texture(window)
    assert tex is not None
    with pytest.raises(ValueError, match="cannot cancel"):
        cmd.cancel()
    with pytest.raises(ValueError, match="already acquired"):
        cmd.wait_and_acquire_swapchain_texture(window)
    with pytest.raises(ValueError, match="acquired"):
        device.release_window(window)
    down = device.create_transfer_buffer(DOWNLOAD, 4096)
    with cmd.begin_copy_pass() as copy, pytest.raises(ValueError, match="write-only"):
        copy.download_from_texture(tex, down)
    other = device.acquire_command_buffer()
    with pytest.raises(ValueError, match="another CommandBuffer"):
        other.begin_render_pass([gpu.ColorTargetInfo(tex)])
    other.cancel()
    cmd.submit()
    device.release_window(window)
    with device.acquire_command_buffer() as cmd, pytest.raises(ValueError, match="not claimed"):
        cmd.wait_and_acquire_swapchain_texture(window)


def test_error_after_acquire_submits(device: gpu.Device, window: sdl3.Window) -> None:
    with pytest.raises(ZeroDivisionError), device.acquire_command_buffer() as cmd:
        print(cmd.wait_and_acquire_swapchain_texture(window), 1 // 0)
    assert "submitted" in repr(cmd)
    # Dropped without submit(): the next acquire must still work.
    device.acquire_command_buffer().wait_and_acquire_swapchain_texture(window)
    with device.acquire_command_buffer() as cmd:
        assert cmd.wait_and_acquire_swapchain_texture(window) is not None


def test_hidden_window_has_no_swapchain_texture(device: gpu.Device, window: sdl3.Window) -> None:
    window.hide()
    sdl3.pump_events()
    cmd = device.acquire_command_buffer()
    assert cmd.wait_and_acquire_swapchain_texture(window) is None
    cmd.cancel()


@pytest.mark.parametrize("how", ["window", "device", "quit"])
def test_teardown_with_acquired_texture(device: gpu.Device, window: sdl3.Window, how: str) -> None:
    cmd = device.acquire_command_buffer()
    tex = cmd.wait_and_acquire_swapchain_texture(window)
    assert tex is not None
    rp = cmd.begin_render_pass([gpu.ColorTargetInfo(tex)])
    if how == "window":
        window.close()
    elif how == "device":
        device.close()
    else:
        sdl3.quit()
    assert "ended" in repr(rp)
    assert "closed" in repr(tex)
    with pytest.raises(ValueError, match="closed"):
        cmd.submit()
    if how == "window":
        with device.acquire_command_buffer() as cmd:
            with pytest.raises(ValueError, match="closed"):
                cmd.wait_and_acquire_swapchain_texture(window)
        device.wait_for_idle()
