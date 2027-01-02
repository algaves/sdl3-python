"""GPU rendering via SDL3's SDL_gpu API (``sdl3.gpu``)."""

from __future__ import annotations

from typing import TYPE_CHECKING, NamedTuple

try:
    from . import (
        GPU_SHADERFORMAT_DXBC,
        GPU_SHADERFORMAT_DXIL,
        GPU_SHADERFORMAT_METALLIB,
        GPU_SHADERFORMAT_MSL,
        GPU_SHADERFORMAT_SPIRV,
        GPUSHADERSTAGE_FRAGMENT,
        GPUSHADERSTAGE_VERTEX,
        Device,
        Shader,
        _gpu_constants,
        get_driver,
        get_drivers,
        get_num_drivers,
        supports_shader_formats,
    )
    from . import GpuBuffer as Buffer
    from . import GpuCommandBuffer as CommandBuffer
    from . import GpuComputePass as ComputePass
    from . import GpuComputePipeline as ComputePipeline
    from . import GpuCopyPass as CopyPass
    from . import GpuFence as Fence
    from . import GpuGraphicsPipeline as GraphicsPipeline
    from . import GpuRenderPass as RenderPass
    from . import GpuSampler as Sampler
    from . import GpuTexture as Texture
    from . import GpuTransferBuffer as TransferBuffer
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.gpu is not available: failed to load SDL_gpu bindings from the native sdl3 extension"
    ) from exc

if TYPE_CHECKING:
    from .rect import FColorLike

# The GPU_TEXTUREFORMAT_*, GPU_LOADOP_*, ... values come from SDL's enums as one
# dict; gpu.pyi lists them all.
globals().update(_gpu_constants)


class ColorTargetBlendState(NamedTuple):
    """How a color target combines new and existing colors."""

    src_color_blendfactor: int
    dst_color_blendfactor: int
    color_blend_op: int
    src_alpha_blendfactor: int
    dst_alpha_blendfactor: int
    alpha_blend_op: int
    color_write_mask: int = 0xF
    enable_blend: bool = True
    enable_color_write_mask: bool = False


class ColorTargetDescription(NamedTuple):
    """Format and blending of one color target of a graphics pipeline."""

    format: int
    blend_state: ColorTargetBlendState | None = None


class VertexBufferDescription(NamedTuple):
    """Layout of the vertex buffer bound to a slot; pitch is the element size in bytes."""

    slot: int
    pitch: int
    input_rate: int = _gpu_constants["GPU_VERTEXINPUTRATE_VERTEX"]


class VertexAttribute(NamedTuple):
    """One vertex shader input read from a vertex buffer."""

    location: int
    buffer_slot: int
    format: int
    offset: int = 0


class RasterizerState(NamedTuple):
    """How primitives are filled and culled, and their depth bias."""

    fill_mode: int = _gpu_constants["GPU_FILLMODE_FILL"]
    cull_mode: int = _gpu_constants["GPU_CULLMODE_NONE"]
    front_face: int = _gpu_constants["GPU_FRONTFACE_COUNTER_CLOCKWISE"]
    depth_bias_constant_factor: float = 0.0
    depth_bias_clamp: float = 0.0
    depth_bias_slope_factor: float = 0.0
    enable_depth_bias: bool = False
    enable_depth_clip: bool = False


class StencilOpState(NamedTuple):
    """Stencil operations for front-facing or back-facing triangles."""

    fail_op: int = _gpu_constants["GPU_STENCILOP_KEEP"]
    pass_op: int = _gpu_constants["GPU_STENCILOP_KEEP"]
    depth_fail_op: int = _gpu_constants["GPU_STENCILOP_KEEP"]
    compare_op: int = _gpu_constants["GPU_COMPAREOP_ALWAYS"]


class DepthStencilState(NamedTuple):
    """Depth and stencil tests of a graphics pipeline."""

    compare_op: int = _gpu_constants["GPU_COMPAREOP_LESS"]
    enable_depth_test: bool = True
    enable_depth_write: bool = True
    enable_stencil_test: bool = False
    back_stencil_state: StencilOpState | None = None
    front_stencil_state: StencilOpState | None = None
    compare_mask: int = 0xFF
    write_mask: int = 0xFF


class ColorTargetInfo(NamedTuple):
    """A texture drawn to by a render pass.

    Unlike SDL, whose zero value is LOAD, ``load_op`` defaults to CLEAR.
    """

    texture: Texture
    clear_color: FColorLike = (0.0, 0.0, 0.0, 0.0)
    load_op: int = _gpu_constants["GPU_LOADOP_CLEAR"]
    store_op: int = _gpu_constants["GPU_STOREOP_STORE"]
    mip_level: int = 0
    layer_or_depth_plane: int = 0
    resolve_texture: Texture | None = None
    resolve_mip_level: int = 0
    resolve_layer: int = 0
    cycle: bool = False
    cycle_resolve_texture: bool = False


class DepthStencilTargetInfo(NamedTuple):
    """The depth-stencil texture of a render pass: cleared, and not stored, by default."""

    texture: Texture
    clear_depth: float = 1.0
    load_op: int = _gpu_constants["GPU_LOADOP_CLEAR"]
    store_op: int = _gpu_constants["GPU_STOREOP_DONT_CARE"]
    stencil_load_op: int = _gpu_constants["GPU_LOADOP_CLEAR"]
    stencil_store_op: int = _gpu_constants["GPU_STOREOP_DONT_CARE"]
    clear_stencil: int = 0
    mip_level: int = 0
    layer: int = 0
    cycle: bool = False


__all__ = [
    "GPUSHADERSTAGE_FRAGMENT",
    "GPUSHADERSTAGE_VERTEX",
    "GPU_SHADERFORMAT_DXBC",
    "GPU_SHADERFORMAT_DXIL",
    "GPU_SHADERFORMAT_METALLIB",
    "GPU_SHADERFORMAT_MSL",
    "GPU_SHADERFORMAT_SPIRV",
    "Buffer",
    "ColorTargetBlendState",
    "ColorTargetDescription",
    "ColorTargetInfo",
    "CommandBuffer",
    "ComputePass",
    "ComputePipeline",
    "CopyPass",
    "DepthStencilState",
    "DepthStencilTargetInfo",
    "Device",
    "Fence",
    "GraphicsPipeline",
    "RasterizerState",
    "RenderPass",
    "Sampler",
    "Shader",
    "StencilOpState",
    "Texture",
    "TransferBuffer",
    "VertexAttribute",
    "VertexBufferDescription",
    "get_driver",
    "get_drivers",
    "get_num_drivers",
    "supports_shader_formats",
]

__all__ += list(_gpu_constants)
