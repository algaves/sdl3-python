from __future__ import annotations

import asyncio
import sys
import threading
from typing import TYPE_CHECKING

import pytest

import sdl3

if TYPE_CHECKING:
    from pathlib import Path


def test_asyncio_load_file_reaper(tmp_path: Path) -> None:
    target = tmp_path / "payload.bin"
    target.write_bytes(b"async-payload")

    async def run() -> bytes:
        return await sdl3.asyncio.load_file(target)

    assert asyncio.run(run()) == b"async-payload"


def test_asyncio_start_without_threads(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    def fail(_thread: threading.Thread) -> None:
        raise RuntimeError("can't start new thread")

    monkeypatch.setattr(threading.Thread, "start", fail)
    target = tmp_path / "payload.bin"
    target.write_bytes(b"no-threads")

    async def run() -> bytes:
        queue = sdl3.asyncio.AsyncIOQueue()
        queue.start()
        assert queue.running
        try:
            return await sdl3.asyncio.load_file(target, queue=queue)
        finally:
            queue.close()
            assert not queue.running

    assert asyncio.run(run()) == b"no-threads"

    if sys.platform == "emscripten":
        return  # Pyodide always has a running loop
    queue = sdl3.asyncio.AsyncIOQueue()
    with pytest.raises(RuntimeError, match="event loop"):
        queue.start()
    assert not queue.running
    queue.close()


def test_asyncio_manual_pump(tmp_path: Path) -> None:
    target = tmp_path / "pump.bin"
    target.write_bytes(b"pump-data")

    async def run() -> bytes:
        queue = sdl3.asyncio.AsyncIOQueue()
        try:
            task = asyncio.create_task(sdl3.asyncio.load_file(target, queue=queue))
            for _ in range(500):
                queue.pump()
                if task.done():
                    break
                await asyncio.sleep(0.005)
            return await task
        finally:
            queue.close()

    assert asyncio.run(run()) == b"pump-data"
