"""Shader translation via SDL_shadercross (``sdl3.shadercross``).

This optional module is only present when sdl3-python was built with
``-DPYSDL3_WITH_SHADERCROSS=ON`` and the SDL_shadercross sources.
"""

try:
    from . import (
        SHADERCROSS_SHADERSTAGE_COMPUTE,
        SHADERCROSS_SHADERSTAGE_FRAGMENT,
        SHADERCROSS_SHADERSTAGE_VERTEX,
        compile_dxbc_from_spirv,
        compile_dxil_from_spirv,
        compile_spirv_from_hlsl,
        get_hlsl_shader_formats,
        get_spirv_shader_formats,
        reflect_graphics_spirv,
        transpile_msl_from_spirv,
    )
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.shadercross is not available: this build of sdl3-python was configured "
        "without SDL_shadercross support (rebuild with -DPYSDL3_WITH_SHADERCROSS=ON)"
    ) from exc

__all__ = [
    "SHADERCROSS_SHADERSTAGE_COMPUTE",
    "SHADERCROSS_SHADERSTAGE_FRAGMENT",
    "SHADERCROSS_SHADERSTAGE_VERTEX",
    "compile_dxbc_from_spirv",
    "compile_dxil_from_spirv",
    "compile_spirv_from_hlsl",
    "get_hlsl_shader_formats",
    "get_spirv_shader_formats",
    "reflect_graphics_spirv",
    "transpile_msl_from_spirv",
]
