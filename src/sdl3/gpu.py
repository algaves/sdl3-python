"""GPU rendering via SDL3's SDL_gpu API (``sdl3.gpu``)."""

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
        get_driver,
        get_drivers,
        get_num_drivers,
        supports_shader_formats,
    )
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.gpu is not available: failed to load SDL_gpu bindings from the native sdl3 extension"
    ) from exc

__all__ = [
    "GPUSHADERSTAGE_FRAGMENT",
    "GPUSHADERSTAGE_VERTEX",
    "GPU_SHADERFORMAT_DXBC",
    "GPU_SHADERFORMAT_DXIL",
    "GPU_SHADERFORMAT_METALLIB",
    "GPU_SHADERFORMAT_MSL",
    "GPU_SHADERFORMAT_SPIRV",
    "Device",
    "Shader",
    "get_driver",
    "get_drivers",
    "get_num_drivers",
    "supports_shader_formats",
]
