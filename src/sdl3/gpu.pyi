from __future__ import annotations

import builtins
from types import TracebackType
from typing import Any, Iterable, NamedTuple

from typing_extensions import Buffer as _Buffer

from . import Window
from .rect import FColorLike as _FColorLike

GPU_SHADERFORMAT_SPIRV: int
GPU_SHADERFORMAT_DXBC: int
GPU_SHADERFORMAT_DXIL: int
GPU_SHADERFORMAT_MSL: int
GPU_SHADERFORMAT_METALLIB: int
GPUSHADERSTAGE_VERTEX: int
GPUSHADERSTAGE_FRAGMENT: int
GPU_TEXTUREFORMAT_INVALID: int
GPU_TEXTUREFORMAT_A8_UNORM: int
GPU_TEXTUREFORMAT_R8_UNORM: int
GPU_TEXTUREFORMAT_R8G8_UNORM: int
GPU_TEXTUREFORMAT_R8G8B8A8_UNORM: int
GPU_TEXTUREFORMAT_R16_UNORM: int
GPU_TEXTUREFORMAT_R16G16_UNORM: int
GPU_TEXTUREFORMAT_R16G16B16A16_UNORM: int
GPU_TEXTUREFORMAT_R10G10B10A2_UNORM: int
GPU_TEXTUREFORMAT_B5G6R5_UNORM: int
GPU_TEXTUREFORMAT_B5G5R5A1_UNORM: int
GPU_TEXTUREFORMAT_B4G4R4A4_UNORM: int
GPU_TEXTUREFORMAT_B8G8R8A8_UNORM: int
GPU_TEXTUREFORMAT_BC1_RGBA_UNORM: int
GPU_TEXTUREFORMAT_BC2_RGBA_UNORM: int
GPU_TEXTUREFORMAT_BC3_RGBA_UNORM: int
GPU_TEXTUREFORMAT_BC4_R_UNORM: int
GPU_TEXTUREFORMAT_BC5_RG_UNORM: int
GPU_TEXTUREFORMAT_BC7_RGBA_UNORM: int
GPU_TEXTUREFORMAT_BC6H_RGB_FLOAT: int
GPU_TEXTUREFORMAT_BC6H_RGB_UFLOAT: int
GPU_TEXTUREFORMAT_R8_SNORM: int
GPU_TEXTUREFORMAT_R8G8_SNORM: int
GPU_TEXTUREFORMAT_R8G8B8A8_SNORM: int
GPU_TEXTUREFORMAT_R16_SNORM: int
GPU_TEXTUREFORMAT_R16G16_SNORM: int
GPU_TEXTUREFORMAT_R16G16B16A16_SNORM: int
GPU_TEXTUREFORMAT_R16_FLOAT: int
GPU_TEXTUREFORMAT_R16G16_FLOAT: int
GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT: int
GPU_TEXTUREFORMAT_R32_FLOAT: int
GPU_TEXTUREFORMAT_R32G32_FLOAT: int
GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT: int
GPU_TEXTUREFORMAT_R11G11B10_UFLOAT: int
GPU_TEXTUREFORMAT_R8_UINT: int
GPU_TEXTUREFORMAT_R8G8_UINT: int
GPU_TEXTUREFORMAT_R8G8B8A8_UINT: int
GPU_TEXTUREFORMAT_R16_UINT: int
GPU_TEXTUREFORMAT_R16G16_UINT: int
GPU_TEXTUREFORMAT_R16G16B16A16_UINT: int
GPU_TEXTUREFORMAT_R32_UINT: int
GPU_TEXTUREFORMAT_R32G32_UINT: int
GPU_TEXTUREFORMAT_R32G32B32A32_UINT: int
GPU_TEXTUREFORMAT_R8_INT: int
GPU_TEXTUREFORMAT_R8G8_INT: int
GPU_TEXTUREFORMAT_R8G8B8A8_INT: int
GPU_TEXTUREFORMAT_R16_INT: int
GPU_TEXTUREFORMAT_R16G16_INT: int
GPU_TEXTUREFORMAT_R16G16B16A16_INT: int
GPU_TEXTUREFORMAT_R32_INT: int
GPU_TEXTUREFORMAT_R32G32_INT: int
GPU_TEXTUREFORMAT_R32G32B32A32_INT: int
GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB: int
GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB: int
GPU_TEXTUREFORMAT_BC1_RGBA_UNORM_SRGB: int
GPU_TEXTUREFORMAT_BC2_RGBA_UNORM_SRGB: int
GPU_TEXTUREFORMAT_BC3_RGBA_UNORM_SRGB: int
GPU_TEXTUREFORMAT_BC7_RGBA_UNORM_SRGB: int
GPU_TEXTUREFORMAT_D16_UNORM: int
GPU_TEXTUREFORMAT_D24_UNORM: int
GPU_TEXTUREFORMAT_D32_FLOAT: int
GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT: int
GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT: int
GPU_TEXTUREFORMAT_ASTC_4x4_UNORM: int
GPU_TEXTUREFORMAT_ASTC_5x4_UNORM: int
GPU_TEXTUREFORMAT_ASTC_5x5_UNORM: int
GPU_TEXTUREFORMAT_ASTC_6x5_UNORM: int
GPU_TEXTUREFORMAT_ASTC_6x6_UNORM: int
GPU_TEXTUREFORMAT_ASTC_8x5_UNORM: int
GPU_TEXTUREFORMAT_ASTC_8x6_UNORM: int
GPU_TEXTUREFORMAT_ASTC_8x8_UNORM: int
GPU_TEXTUREFORMAT_ASTC_10x5_UNORM: int
GPU_TEXTUREFORMAT_ASTC_10x6_UNORM: int
GPU_TEXTUREFORMAT_ASTC_10x8_UNORM: int
GPU_TEXTUREFORMAT_ASTC_10x10_UNORM: int
GPU_TEXTUREFORMAT_ASTC_12x10_UNORM: int
GPU_TEXTUREFORMAT_ASTC_12x12_UNORM: int
GPU_TEXTUREFORMAT_ASTC_4x4_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_5x4_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_5x5_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_6x5_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_6x6_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_8x5_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_8x6_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_8x8_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_10x5_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_10x6_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_10x8_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_10x10_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_12x10_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_12x12_UNORM_SRGB: int
GPU_TEXTUREFORMAT_ASTC_4x4_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_5x4_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_5x5_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_6x5_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_6x6_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_8x5_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_8x6_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_8x8_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_10x5_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_10x6_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_10x8_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_10x10_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_12x10_FLOAT: int
GPU_TEXTUREFORMAT_ASTC_12x12_FLOAT: int
GPU_TEXTUREUSAGE_SAMPLER: int
GPU_TEXTUREUSAGE_COLOR_TARGET: int
GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET: int
GPU_TEXTUREUSAGE_GRAPHICS_STORAGE_READ: int
GPU_TEXTUREUSAGE_COMPUTE_STORAGE_READ: int
GPU_TEXTUREUSAGE_COMPUTE_STORAGE_WRITE: int
GPU_TEXTUREUSAGE_COMPUTE_STORAGE_SIMULTANEOUS_READ_WRITE: int
GPU_TEXTURETYPE_2D: int
GPU_TEXTURETYPE_2D_ARRAY: int
GPU_TEXTURETYPE_3D: int
GPU_TEXTURETYPE_CUBE: int
GPU_TEXTURETYPE_CUBE_ARRAY: int
GPU_SAMPLECOUNT_1: int
GPU_SAMPLECOUNT_2: int
GPU_SAMPLECOUNT_4: int
GPU_SAMPLECOUNT_8: int
GPU_BUFFERUSAGE_VERTEX: int
GPU_BUFFERUSAGE_INDEX: int
GPU_BUFFERUSAGE_INDIRECT: int
GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ: int
GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ: int
GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE: int
GPU_TRANSFERBUFFERUSAGE_UPLOAD: int
GPU_TRANSFERBUFFERUSAGE_DOWNLOAD: int
GPU_PRIMITIVETYPE_TRIANGLELIST: int
GPU_PRIMITIVETYPE_TRIANGLESTRIP: int
GPU_PRIMITIVETYPE_LINELIST: int
GPU_PRIMITIVETYPE_LINESTRIP: int
GPU_PRIMITIVETYPE_POINTLIST: int
GPU_LOADOP_LOAD: int
GPU_LOADOP_CLEAR: int
GPU_LOADOP_DONT_CARE: int
GPU_STOREOP_STORE: int
GPU_STOREOP_DONT_CARE: int
GPU_STOREOP_RESOLVE: int
GPU_STOREOP_RESOLVE_AND_STORE: int
GPU_INDEXELEMENTSIZE_16BIT: int
GPU_INDEXELEMENTSIZE_32BIT: int
GPU_VERTEXELEMENTFORMAT_INVALID: int
GPU_VERTEXELEMENTFORMAT_INT: int
GPU_VERTEXELEMENTFORMAT_INT2: int
GPU_VERTEXELEMENTFORMAT_INT3: int
GPU_VERTEXELEMENTFORMAT_INT4: int
GPU_VERTEXELEMENTFORMAT_UINT: int
GPU_VERTEXELEMENTFORMAT_UINT2: int
GPU_VERTEXELEMENTFORMAT_UINT3: int
GPU_VERTEXELEMENTFORMAT_UINT4: int
GPU_VERTEXELEMENTFORMAT_FLOAT: int
GPU_VERTEXELEMENTFORMAT_FLOAT2: int
GPU_VERTEXELEMENTFORMAT_FLOAT3: int
GPU_VERTEXELEMENTFORMAT_FLOAT4: int
GPU_VERTEXELEMENTFORMAT_BYTE2: int
GPU_VERTEXELEMENTFORMAT_BYTE4: int
GPU_VERTEXELEMENTFORMAT_UBYTE2: int
GPU_VERTEXELEMENTFORMAT_UBYTE4: int
GPU_VERTEXELEMENTFORMAT_BYTE2_NORM: int
GPU_VERTEXELEMENTFORMAT_BYTE4_NORM: int
GPU_VERTEXELEMENTFORMAT_UBYTE2_NORM: int
GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM: int
GPU_VERTEXELEMENTFORMAT_SHORT2: int
GPU_VERTEXELEMENTFORMAT_SHORT4: int
GPU_VERTEXELEMENTFORMAT_USHORT2: int
GPU_VERTEXELEMENTFORMAT_USHORT4: int
GPU_VERTEXELEMENTFORMAT_SHORT2_NORM: int
GPU_VERTEXELEMENTFORMAT_SHORT4_NORM: int
GPU_VERTEXELEMENTFORMAT_USHORT2_NORM: int
GPU_VERTEXELEMENTFORMAT_USHORT4_NORM: int
GPU_VERTEXELEMENTFORMAT_HALF2: int
GPU_VERTEXELEMENTFORMAT_HALF4: int
GPU_VERTEXINPUTRATE_VERTEX: int
GPU_VERTEXINPUTRATE_INSTANCE: int
GPU_FILLMODE_FILL: int
GPU_FILLMODE_LINE: int
GPU_CULLMODE_NONE: int
GPU_CULLMODE_FRONT: int
GPU_CULLMODE_BACK: int
GPU_FRONTFACE_COUNTER_CLOCKWISE: int
GPU_FRONTFACE_CLOCKWISE: int
GPU_COMPAREOP_INVALID: int
GPU_COMPAREOP_NEVER: int
GPU_COMPAREOP_LESS: int
GPU_COMPAREOP_EQUAL: int
GPU_COMPAREOP_LESS_OR_EQUAL: int
GPU_COMPAREOP_GREATER: int
GPU_COMPAREOP_NOT_EQUAL: int
GPU_COMPAREOP_GREATER_OR_EQUAL: int
GPU_COMPAREOP_ALWAYS: int
GPU_STENCILOP_INVALID: int
GPU_STENCILOP_KEEP: int
GPU_STENCILOP_ZERO: int
GPU_STENCILOP_REPLACE: int
GPU_STENCILOP_INCREMENT_AND_CLAMP: int
GPU_STENCILOP_DECREMENT_AND_CLAMP: int
GPU_STENCILOP_INVERT: int
GPU_STENCILOP_INCREMENT_AND_WRAP: int
GPU_STENCILOP_DECREMENT_AND_WRAP: int
GPU_BLENDOP_INVALID: int
GPU_BLENDOP_ADD: int
GPU_BLENDOP_SUBTRACT: int
GPU_BLENDOP_REVERSE_SUBTRACT: int
GPU_BLENDOP_MIN: int
GPU_BLENDOP_MAX: int
GPU_BLENDFACTOR_INVALID: int
GPU_BLENDFACTOR_ZERO: int
GPU_BLENDFACTOR_ONE: int
GPU_BLENDFACTOR_SRC_COLOR: int
GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR: int
GPU_BLENDFACTOR_DST_COLOR: int
GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR: int
GPU_BLENDFACTOR_SRC_ALPHA: int
GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA: int
GPU_BLENDFACTOR_DST_ALPHA: int
GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA: int
GPU_BLENDFACTOR_CONSTANT_COLOR: int
GPU_BLENDFACTOR_ONE_MINUS_CONSTANT_COLOR: int
GPU_BLENDFACTOR_SRC_ALPHA_SATURATE: int
GPU_COLORCOMPONENT_R: int
GPU_COLORCOMPONENT_G: int
GPU_COLORCOMPONENT_B: int
GPU_COLORCOMPONENT_A: int
GPU_FILTER_NEAREST: int
GPU_FILTER_LINEAR: int
GPU_SAMPLERMIPMAPMODE_NEAREST: int
GPU_SAMPLERMIPMAPMODE_LINEAR: int
GPU_SAMPLERADDRESSMODE_REPEAT: int
GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT: int
GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE: int
GPU_CUBEMAPFACE_POSITIVEX: int
GPU_CUBEMAPFACE_NEGATIVEX: int
GPU_CUBEMAPFACE_POSITIVEY: int
GPU_CUBEMAPFACE_NEGATIVEY: int
GPU_CUBEMAPFACE_POSITIVEZ: int
GPU_CUBEMAPFACE_NEGATIVEZ: int

_Bytes = _Buffer

class ColorTargetBlendState(NamedTuple):
    src_color_blendfactor: int
    dst_color_blendfactor: int
    color_blend_op: int
    src_alpha_blendfactor: int
    dst_alpha_blendfactor: int
    alpha_blend_op: int
    color_write_mask: int = ...
    enable_blend: bool = ...
    enable_color_write_mask: bool = ...

class ColorTargetDescription(NamedTuple):
    format: int
    blend_state: ColorTargetBlendState | None = ...

class VertexBufferDescription(NamedTuple):
    slot: int
    pitch: int
    input_rate: int = ...

class VertexAttribute(NamedTuple):
    location: int
    buffer_slot: int
    format: int
    offset: int = ...

class RasterizerState(NamedTuple):
    fill_mode: int = ...
    cull_mode: int = ...
    front_face: int = ...
    depth_bias_constant_factor: float = ...
    depth_bias_clamp: float = ...
    depth_bias_slope_factor: float = ...
    enable_depth_bias: bool = ...
    enable_depth_clip: bool = ...

class StencilOpState(NamedTuple):
    fail_op: int = ...
    pass_op: int = ...
    depth_fail_op: int = ...
    compare_op: int = ...

class DepthStencilState(NamedTuple):
    compare_op: int = ...
    enable_depth_test: bool = ...
    enable_depth_write: bool = ...
    enable_stencil_test: bool = ...
    back_stencil_state: StencilOpState | None = ...
    front_stencil_state: StencilOpState | None = ...
    compare_mask: int = ...
    write_mask: int = ...

class ColorTargetInfo(NamedTuple):
    texture: Texture
    clear_color: _FColorLike = ...
    load_op: int = ...
    store_op: int = ...
    mip_level: int = ...
    layer_or_depth_plane: int = ...
    resolve_texture: Texture | None = ...
    resolve_mip_level: int = ...
    resolve_layer: int = ...
    cycle: bool = ...
    cycle_resolve_texture: bool = ...

class DepthStencilTargetInfo(NamedTuple):
    texture: Texture
    clear_depth: float = ...
    load_op: int = ...
    store_op: int = ...
    stencil_load_op: int = ...
    stencil_store_op: int = ...
    clear_stencil: int = ...
    mip_level: int = ...
    layer: int = ...
    cycle: bool = ...

class Device:
    def __init__(
        self, shader_formats: int = ..., debug: bool = False, name: str | None = None
    ) -> None: ...
    @property
    def driver(self) -> str: ...
    @property
    def shader_formats(self) -> int: ...
    def claim_window(self, window: Window) -> None: ...
    def release_window(self, window: Window) -> None: ...
    def swapchain_format(self, window: Window) -> int: ...
    def create_shader(
        self,
        code: _Bytes,
        format: int,
        stage: int,
        entrypoint: str = "main",
        num_samplers: int = 0,
        num_storage_textures: int = 0,
        num_storage_buffers: int = 0,
        num_uniform_buffers: int = 0,
    ) -> Shader: ...
    def supports_texture_format(self, format: int, type: int, usage: int) -> bool: ...
    def create_graphics_pipeline(
        self,
        vertex_shader: Shader,
        fragment_shader: Shader,
        *,
        color_targets: Iterable[ColorTargetDescription] = ...,
        vertex_buffers: Iterable[VertexBufferDescription] = ...,
        vertex_attributes: Iterable[VertexAttribute] = ...,
        primitive_type: int = ...,
        rasterizer_state: RasterizerState | None = None,
        depth_stencil_state: DepthStencilState | None = None,
        depth_stencil_format: int = ...,
        sample_count: int = ...,
        enable_alpha_to_coverage: bool = False,
    ) -> GraphicsPipeline: ...
    def create_compute_pipeline(
        self,
        code: _Bytes,
        format: int,
        entrypoint: str = "main",
        *,
        num_samplers: int = 0,
        num_readonly_storage_textures: int = 0,
        num_readonly_storage_buffers: int = 0,
        num_readwrite_storage_textures: int = 0,
        num_readwrite_storage_buffers: int = 0,
        num_uniform_buffers: int = 0,
        threadcount_x: int = 1,
        threadcount_y: int = 1,
        threadcount_z: int = 1,
    ) -> ComputePipeline: ...
    def create_buffer(self, usage: int, size: int) -> Buffer: ...
    def create_transfer_buffer(self, usage: int, size: int) -> TransferBuffer: ...
    def create_texture(
        self,
        format: int,
        usage: int,
        width: int,
        height: int,
        *,
        type: int = ...,
        layer_count_or_depth: int = 1,
        num_levels: int = 1,
        sample_count: int = ...,
    ) -> Texture: ...
    def create_sampler(
        self,
        *,
        min_filter: int = ...,
        mag_filter: int = ...,
        mipmap_mode: int = ...,
        address_mode_u: int = ...,
        address_mode_v: int = ...,
        address_mode_w: int = ...,
        mip_lod_bias: float = 0.0,
        max_anisotropy: float | None = None,
        compare_op: int | None = None,
        min_lod: float = 0.0,
        max_lod: float = 1000.0,
    ) -> Sampler: ...
    def acquire_command_buffer(self) -> CommandBuffer: ...
    def wait_for_idle(self) -> None: ...
    def wait_for_fences(self, fences: Iterable[Fence], wait_all: bool = True) -> None: ...
    def query_fence(self, fence: Fence) -> bool: ...
    def close(self) -> None: ...
    def __enter__(self) -> Device: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class Shader:
    def close(self) -> None: ...
    def __enter__(self) -> Shader: ...
    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None: ...

class GraphicsPipeline:
    def close(self) -> None: ...
    def __enter__(self) -> GraphicsPipeline: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class ComputePipeline:
    def close(self) -> None: ...
    def __enter__(self) -> ComputePipeline: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class Buffer:
    @property
    def size(self) -> int: ...
    @property
    def usage(self) -> int: ...
    def close(self) -> None: ...
    def __enter__(self) -> Buffer: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class TransferBuffer:
    @property
    def size(self) -> int: ...
    @property
    def usage(self) -> int: ...
    def write(self, data: _Bytes, offset: int = 0, cycle: bool = False) -> None: ...
    def read(self, offset: int = 0, size: int | None = None) -> bytes: ...
    def close(self) -> None: ...
    def __enter__(self) -> TransferBuffer: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class Texture:
    @property
    def format(self) -> int: ...
    @property
    def usage(self) -> int: ...
    @property
    def width(self) -> int: ...
    @property
    def height(self) -> int: ...
    @property
    def layer_count_or_depth(self) -> int: ...
    @property
    def num_levels(self) -> int: ...
    @property
    def sample_count(self) -> int: ...
    @property
    def type(self) -> int: ...
    def close(self) -> None: ...
    def __enter__(self) -> Texture: ...
    def __exit__(
        self,
        exc_type: builtins.type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class Sampler:
    def close(self) -> None: ...
    def __enter__(self) -> Sampler: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class Fence:
    def close(self) -> None: ...
    def __enter__(self) -> Fence: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

_StorageTexture = (
    Texture
    | tuple[Texture]
    | tuple[Texture, int]
    | tuple[Texture, int, int]
    | tuple[Texture, int, int, bool]
)
_StorageBuffer = Buffer | tuple[Buffer] | tuple[Buffer, bool]

class CommandBuffer:
    def submit(self) -> None: ...
    def submit_and_acquire_fence(self) -> Fence: ...
    def cancel(self) -> None: ...
    def wait_and_acquire_swapchain_texture(self, window: Window) -> Texture | None: ...
    def begin_render_pass(
        self,
        color_targets: Iterable[ColorTargetInfo] = ...,
        depth_stencil_target: DepthStencilTargetInfo | None = None,
    ) -> RenderPass: ...
    def begin_compute_pass(
        self,
        storage_textures: Iterable[_StorageTexture] = ...,
        storage_buffers: Iterable[_StorageBuffer] = ...,
    ) -> ComputePass: ...
    def begin_copy_pass(self) -> CopyPass: ...
    def push_vertex_uniform_data(self, slot: int, data: _Bytes) -> None: ...
    def push_fragment_uniform_data(self, slot: int, data: _Bytes) -> None: ...
    def push_compute_uniform_data(self, slot: int, data: _Bytes) -> None: ...
    def generate_mipmaps(self, texture: Texture) -> None: ...
    def __enter__(self) -> CommandBuffer: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class RenderPass:
    def bind_graphics_pipeline(self, pipeline: GraphicsPipeline) -> None: ...
    def set_viewport(
        self,
        x: float,
        y: float,
        w: float,
        h: float,
        min_depth: float = 0.0,
        max_depth: float = 1.0,
    ) -> None: ...
    def set_scissor(self, x: int, y: int, w: int, h: int) -> None: ...
    def set_blend_constants(self, r: float, g: float, b: float, a: float) -> None: ...
    def set_stencil_reference(self, reference: int) -> None: ...
    def bind_vertex_buffers(
        self, first_slot: int, bindings: Iterable[Buffer | tuple[Buffer, int]]
    ) -> None: ...
    def bind_index_buffer(
        self, buffer: Buffer, index_element_size: int, offset: int = 0
    ) -> None: ...
    def bind_vertex_samplers(
        self, first_slot: int, bindings: Iterable[tuple[Texture, Sampler]]
    ) -> None: ...
    def bind_vertex_storage_textures(
        self, first_slot: int, bindings: Iterable[Texture]
    ) -> None: ...
    def bind_vertex_storage_buffers(self, first_slot: int, bindings: Iterable[Buffer]) -> None: ...
    def bind_fragment_samplers(
        self, first_slot: int, bindings: Iterable[tuple[Texture, Sampler]]
    ) -> None: ...
    def bind_fragment_storage_textures(
        self, first_slot: int, bindings: Iterable[Texture]
    ) -> None: ...
    def bind_fragment_storage_buffers(
        self, first_slot: int, bindings: Iterable[Buffer]
    ) -> None: ...
    def draw_primitives(
        self,
        num_vertices: int,
        num_instances: int = 1,
        first_vertex: int = 0,
        first_instance: int = 0,
    ) -> None: ...
    def draw_indexed_primitives(
        self,
        num_indices: int,
        num_instances: int = 1,
        first_index: int = 0,
        vertex_offset: int = 0,
        first_instance: int = 0,
    ) -> None: ...
    def draw_primitives_indirect(
        self, buffer: Buffer, offset: int = 0, draw_count: int = 1
    ) -> None: ...
    def draw_indexed_primitives_indirect(
        self, buffer: Buffer, offset: int = 0, draw_count: int = 1
    ) -> None: ...
    def end(self) -> None: ...
    def __enter__(self) -> RenderPass: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class ComputePass:
    def bind_compute_pipeline(self, pipeline: ComputePipeline) -> None: ...
    def bind_samplers(
        self, first_slot: int, bindings: Iterable[tuple[Texture, Sampler]]
    ) -> None: ...
    def bind_storage_textures(self, first_slot: int, bindings: Iterable[Texture]) -> None: ...
    def bind_storage_buffers(self, first_slot: int, bindings: Iterable[Buffer]) -> None: ...
    def dispatch(self, groupcount_x: int, groupcount_y: int = 1, groupcount_z: int = 1) -> None: ...
    def dispatch_indirect(self, buffer: Buffer, offset: int = 0) -> None: ...
    def end(self) -> None: ...
    def __enter__(self) -> ComputePass: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

class CopyPass:
    def upload_to_texture(
        self,
        source: TransferBuffer,
        destination: Texture,
        *,
        offset: int = 0,
        pixels_per_row: int = 0,
        rows_per_layer: int = 0,
        mip_level: int = 0,
        layer: int = 0,
        x: int = 0,
        y: int = 0,
        z: int = 0,
        w: int | None = None,
        h: int | None = None,
        d: int | None = None,
        cycle: bool = False,
    ) -> None: ...
    def download_from_texture(
        self,
        source: Texture,
        destination: TransferBuffer,
        *,
        offset: int = 0,
        pixels_per_row: int = 0,
        rows_per_layer: int = 0,
        mip_level: int = 0,
        layer: int = 0,
        x: int = 0,
        y: int = 0,
        z: int = 0,
        w: int | None = None,
        h: int | None = None,
        d: int | None = None,
    ) -> None: ...
    def upload_to_buffer(
        self,
        source: TransferBuffer,
        destination: Buffer,
        size: int | None = None,
        *,
        source_offset: int = 0,
        destination_offset: int = 0,
        cycle: bool = False,
    ) -> None: ...
    def copy_buffer_to_buffer(
        self,
        source: Buffer,
        destination: Buffer,
        size: int | None = None,
        *,
        source_offset: int = 0,
        destination_offset: int = 0,
        cycle: bool = False,
    ) -> None: ...
    def download_from_buffer(
        self,
        source: Buffer,
        destination: TransferBuffer,
        size: int | None = None,
        *,
        source_offset: int = 0,
        destination_offset: int = 0,
    ) -> None: ...
    def copy_texture_to_texture(
        self,
        source: Texture,
        destination: Texture,
        w: int | None = None,
        h: int | None = None,
        d: int | None = None,
        *,
        source_mip_level: int = 0,
        source_layer: int = 0,
        source_x: int = 0,
        source_y: int = 0,
        source_z: int = 0,
        destination_mip_level: int = 0,
        destination_layer: int = 0,
        destination_x: int = 0,
        destination_y: int = 0,
        destination_z: int = 0,
        cycle: bool = False,
    ) -> None: ...
    def end(self) -> None: ...
    def __enter__(self) -> CopyPass: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None = ...,
        exc_val: BaseException | None = ...,
        exc_tb: TracebackType | None = ...,
    ) -> None: ...

def get_num_drivers() -> int: ...
def get_driver(index: int) -> str: ...
def get_drivers() -> list[str]: ...
def supports_shader_formats(formats: int, name: str | None = None) -> bool: ...
