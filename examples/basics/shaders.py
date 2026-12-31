"""Shaders: transpile and reflect HLSL with sdl3.shadercross, create GPU Shader objects.

Compiles the bundled triangle HLSL shaders to SPIR-V, reflects their
metadata, then creates SDL_gpu Shader objects when a GPU device is available.
If sdl3.shadercross is not built, prints that clearly and exits.
"""

from __future__ import annotations

from pathlib import Path

import sdl3

try:
    from sdl3 import gpu as sdl_gpu
    from sdl3 import shadercross
except ImportError as exc:
    print(f"optional shader module is not available in this build: {exc}")
    raise SystemExit(0) from exc

SHADERS = Path(__file__).resolve().parent.parent / "assets" / "shaders"


def main() -> None:
    vert_src = (SHADERS / "triangle.vert.hlsl").read_text()
    frag_src = (SHADERS / "triangle.frag.hlsl").read_text()

    vert_spirv = shadercross.compile_spirv_from_hlsl(
        vert_src, "main", shadercross.SHADERCROSS_SHADERSTAGE_VERTEX
    )
    frag_spirv = shadercross.compile_spirv_from_hlsl(
        frag_src, "main", shadercross.SHADERCROSS_SHADERSTAGE_FRAGMENT
    )
    print(f"compiled HLSL to SPIR-V: vertex {len(vert_spirv)} B, fragment {len(frag_spirv)} B")
    print(
        f"HLSL formats: {shadercross.get_hlsl_shader_formats()}, "
        f"SPIR-V formats: {shadercross.get_spirv_shader_formats()}"
    )

    metadata = shadercross.reflect_graphics_spirv(vert_spirv)
    print(
        f"vertex shader reflection: inputs={metadata['inputs']}, "
        f"uniform buffers={metadata['num_uniform_buffers']}"
    )
    metadata = shadercross.reflect_graphics_spirv(frag_spirv)
    print(f"fragment shader reflection: outputs={metadata['outputs']}")

    sdl3.init()
    try:
        try:
            with sdl_gpu.Device() as device:
                print(f"creating GPU shaders on {device.driver}")
                with device.create_shader(
                    vert_spirv,
                    sdl_gpu.GPU_SHADERFORMAT_SPIRV,
                    sdl_gpu.GPUSHADERSTAGE_VERTEX,
                    "main",
                ):
                    pass
                with device.create_shader(
                    frag_spirv,
                    sdl_gpu.GPU_SHADERFORMAT_SPIRV,
                    sdl_gpu.GPUSHADERSTAGE_FRAGMENT,
                    "main",
                ):
                    pass
                print("GPU shader objects created and released")
        except sdl3.SdlError as exc:
            print(f"no usable GPU device available: {exc}")
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
