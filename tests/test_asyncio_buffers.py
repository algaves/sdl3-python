"""``AsyncIO.write_async`` holds its buffer until SDL is done with it."""

from __future__ import annotations

from typing import TYPE_CHECKING, Any

import pytest

import sdl3
from sdl3.asyncio import _RawAsyncIO as AsyncIO
from sdl3.asyncio import _RawAsyncIOQueue as AsyncIOQueue

if TYPE_CHECKING:
    from pathlib import Path


def start_write(tmp_path: Path, data: Any, token: int = 1, queue: Any = None) -> tuple[Any, Any]:
    queue = queue or AsyncIOQueue()
    handle = AsyncIO.open_async(str(tmp_path / "out.bin"), "w")
    handle.write_async(queue, data, 0, token)
    return queue, handle


def assert_held(data: bytearray) -> None:
    with pytest.raises(BufferError):
        data.append(0)


@pytest.mark.parametrize("collect", ["wait", "poll"])
def test_buffer_is_held_until_the_result_is_collected(tmp_path: Path, collect: str) -> None:
    data = bytearray(b"x" * 4096)
    queue, handle = start_write(tmp_path, data)
    assert_held(data)

    if collect == "wait":
        outcome = queue.wait_result(5000)
    else:
        outcome = None
        while outcome is None:
            outcome = queue.poll_result()
    assert outcome["result"] == "complete"

    data.append(0)
    handle.close()
    queue.close()
    assert (tmp_path / "out.bin").read_bytes() == b"x" * 4096


@pytest.mark.parametrize("destroy", ["close", "dealloc", "init"])
def test_buffer_is_released_when_the_queue_is_destroyed(tmp_path: Path, destroy: str) -> None:
    data = bytearray(b"y" * 16)
    queue, handle = start_write(tmp_path, data)
    assert_held(data)

    if destroy == "close":
        queue.close()
    elif destroy == "init":
        queue.__init__()
    else:
        del queue

    data.append(0)
    handle.close()


def test_rejected_write_releases_at_once(tmp_path: Path) -> None:
    data = bytearray(b"z")
    queue = AsyncIOQueue()
    handle = AsyncIO.open_async(str(tmp_path / "out.bin"), "w")
    handle.close()
    with pytest.raises(ValueError, match="closed"):
        handle.write_async(queue, data, 0, 1)
    data.append(0)
    queue.close()


def test_writes_sharing_a_token_are_each_released(tmp_path: Path) -> None:
    first, second = bytearray(b"1" * 8), bytearray(b"2" * 8)
    queue = AsyncIOQueue()
    _, a = start_write(tmp_path, first, queue=queue)
    b = AsyncIO.open_async(str(tmp_path / "other.bin"), "w")
    b.write_async(queue, second, 0, 1)
    assert_held(first)
    assert_held(second)

    assert queue.wait_result(5000) is not None
    assert queue.wait_result(5000) is not None

    first.append(0)
    second.append(0)
    a.close()
    b.close()
    queue.close()


def test_surface_as_data(tmp_path: Path) -> None:
    # Releasing a Surface view takes the module lock: this would deadlock
    # if the queue released its buffers while holding it.
    surface = sdl3.Surface(4, 4)
    queue, handle = start_write(tmp_path, surface)
    assert queue.wait_result(5000)["bytes_transferred"] == 64
    handle.close()
    queue.close()
    surface.close()
