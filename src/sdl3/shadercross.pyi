from __future__ import annotations

from typing import Any

SHADERCROSS_SHADERSTAGE_VERTEX: int
SHADERCROSS_SHADERSTAGE_FRAGMENT: int
SHADERCROSS_SHADERSTAGE_COMPUTE: int

def get_hlsl_shader_formats() -> int: ...
def get_spirv_shader_formats() -> int: ...
def compile_spirv_from_hlsl(
    source: str,
    entrypoint: str = "main",
    stage: int = 0,
    include_dir: str | None = None,
) -> bytes: ...
def compile_dxbc_from_spirv(
    spirv: bytes | bytearray | memoryview, entrypoint: str = "main", stage: int = 0
) -> bytes: ...
def compile_dxil_from_spirv(
    spirv: bytes | bytearray | memoryview, entrypoint: str = "main", stage: int = 0
) -> bytes: ...
def transpile_msl_from_spirv(
    spirv: bytes | bytearray | memoryview, entrypoint: str = "main", stage: int = 0
) -> str: ...
def reflect_graphics_spirv(
    spirv: bytes | bytearray | memoryview,
) -> dict[str, Any]: ...
