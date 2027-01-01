"""Pythonic bindings for SDL3 blend modes (SDL_blendmode.h)."""

from __future__ import annotations

from enum import IntEnum, IntFlag

from . import (
    BLENDFACTOR_DST_ALPHA,
    BLENDFACTOR_DST_COLOR,
    BLENDFACTOR_ONE,
    BLENDFACTOR_ONE_MINUS_DST_ALPHA,
    BLENDFACTOR_ONE_MINUS_DST_COLOR,
    BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
    BLENDFACTOR_ONE_MINUS_SRC_COLOR,
    BLENDFACTOR_SRC_ALPHA,
    BLENDFACTOR_SRC_COLOR,
    BLENDFACTOR_ZERO,
    BLENDMODE_ADD,
    BLENDMODE_ADD_PREMULTIPLIED,
    BLENDMODE_BLEND,
    BLENDMODE_BLEND_PREMULTIPLIED,
    BLENDMODE_INVALID,
    BLENDMODE_MOD,
    BLENDMODE_MUL,
    BLENDMODE_NONE,
    BLENDOP_ADD,
    BLENDOP_MAXIMUM,
    BLENDOP_MINIMUM,
    BLENDOP_REV_SUBTRACT,
    BLENDOP_SUBTRACT,
    blend_compose,
)


class BlendMode(IntFlag):
    """Predefined SDL3 blend mode flags."""

    NONE = BLENDMODE_NONE
    BLEND = BLENDMODE_BLEND
    BLEND_PREMULTIPLIED = BLENDMODE_BLEND_PREMULTIPLIED
    ADD = BLENDMODE_ADD
    ADD_PREMULTIPLIED = BLENDMODE_ADD_PREMULTIPLIED
    MOD = BLENDMODE_MOD
    MUL = BLENDMODE_MUL
    INVALID = BLENDMODE_INVALID


class BlendOperation(IntEnum):
    """Blend operations used when combining source and destination components."""

    ADD = BLENDOP_ADD
    SUBTRACT = BLENDOP_SUBTRACT
    REV_SUBTRACT = BLENDOP_REV_SUBTRACT
    MINIMUM = BLENDOP_MINIMUM
    MAXIMUM = BLENDOP_MAXIMUM


class BlendFactor(IntEnum):
    """Normalized factors used to multiply pixel components before blending."""

    ZERO = BLENDFACTOR_ZERO
    ONE = BLENDFACTOR_ONE
    SRC_COLOR = BLENDFACTOR_SRC_COLOR
    ONE_MINUS_SRC_COLOR = BLENDFACTOR_ONE_MINUS_SRC_COLOR
    SRC_ALPHA = BLENDFACTOR_SRC_ALPHA
    ONE_MINUS_SRC_ALPHA = BLENDFACTOR_ONE_MINUS_SRC_ALPHA
    DST_COLOR = BLENDFACTOR_DST_COLOR
    ONE_MINUS_DST_COLOR = BLENDFACTOR_ONE_MINUS_DST_COLOR
    DST_ALPHA = BLENDFACTOR_DST_ALPHA
    ONE_MINUS_DST_ALPHA = BLENDFACTOR_ONE_MINUS_DST_ALPHA


def compose(  # noqa: PLR0917
    src_color: BlendFactor | int,
    dst_color: BlendFactor | int,
    color_op: BlendOperation | int,
    src_alpha: BlendFactor | int,
    dst_alpha: BlendFactor | int,
    alpha_op: BlendOperation | int,
) -> int:
    """Compose a custom SDL3 blend mode from factors and operations."""
    return int(
        blend_compose(
            int(src_color),
            int(dst_color),
            int(color_op),
            int(src_alpha),
            int(dst_alpha),
            int(alpha_op),
        )
    )


__all__: list[str] = [
    "BlendFactor",
    "BlendMode",
    "BlendOperation",
    "compose",
]
