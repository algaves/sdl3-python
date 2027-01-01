from __future__ import annotations

from enum import IntEnum, IntFlag

class BlendMode(IntFlag):
    NONE = 0x00000000
    BLEND = 0x00000001
    BLEND_PREMULTIPLIED = 0x00000010
    ADD = 0x00000002
    ADD_PREMULTIPLIED = 0x00000020
    MOD = 0x00000004
    MUL = 0x00000008
    INVALID = 0x7FFFFFFF

class BlendOperation(IntEnum):
    ADD = 0x1
    SUBTRACT = 0x2
    REV_SUBTRACT = 0x3
    MINIMUM = 0x4
    MAXIMUM = 0x5

class BlendFactor(IntEnum):
    ZERO = 0x1
    ONE = 0x2
    SRC_COLOR = 0x3
    ONE_MINUS_SRC_COLOR = 0x4
    SRC_ALPHA = 0x5
    ONE_MINUS_SRC_ALPHA = 0x6
    DST_COLOR = 0x7
    ONE_MINUS_DST_COLOR = 0x8
    DST_ALPHA = 0x9
    ONE_MINUS_DST_ALPHA = 0xA

def compose(
    src_color: BlendFactor | int,
    dst_color: BlendFactor | int,
    color_op: BlendOperation | int,
    src_alpha: BlendFactor | int,
    dst_alpha: BlendFactor | int,
    alpha_op: BlendOperation | int,
) -> int: ...
