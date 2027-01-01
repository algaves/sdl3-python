from __future__ import annotations

from typing import TYPE_CHECKING

import pytest

import sdl3

if TYPE_CHECKING:
    from pathlib import Path


def test_iostream_from_bytes_read_seek() -> None:
    with sdl3.IOStream.from_bytes(b"hello sdl3") as stream:
        assert stream.readable()
        assert not stream.closed
        assert stream.read(5) == b"hello"
        assert stream.tell() == 5
        assert stream.read() == b" sdl3"
        assert stream.seek(0) == 0
        buf = bytearray(5)
        assert stream.readinto(buf) == 5
        assert bytes(buf) == b"hello"
    assert stream.closed


def test_iostream_from_file_pathlike(tmp_path: Path) -> None:
    target = tmp_path / "sample.bin"
    with sdl3.IOStream.from_file(target, "wb") as out:
        assert out.writable()
        assert out.write(b"abc123") == 6
        out.flush()

    with sdl3.IOStream.from_file(target, "rb") as inp:
        assert inp.read() == b"abc123"
        assert "IOStream" in repr(inp)

    with pytest.raises(ValueError, match="closed"):
        inp.read(1)
