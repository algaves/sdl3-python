"""Async file I/O via SDL3's ``SDL_AsyncIO`` API (``sdl3.asyncio``)."""

from __future__ import annotations

import asyncio
import itertools
import threading
from typing import TYPE_CHECKING, Any, Union

try:
    from . import (
        AsyncIO as _RawAsyncIO,
    )
    from . import (
        AsyncIOQueue as _RawAsyncIOQueue,
    )
    from . import (
        SdlError,
        asyncio_load_file,
    )
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.asyncio is not available: failed to load SDL_AsyncIO bindings "
        "from the native sdl3 extension"
    ) from exc

if TYPE_CHECKING:
    import os

PathLike = Union[str, bytes, "os.PathLike[str]", "os.PathLike[bytes]"]
BufferLike = Union[bytes, bytearray, memoryview]


class AsyncIOQueue:
    """Completion queue bridging SDL3's ``SDL_AsyncIOQueue`` to :mod:`asyncio`.

    Supports two completion modes:

    * **Manual mode** (default, zero threads): call :meth:`pump` once per frame
      to drain completed operations and resolve their awaiting futures.
    * **Reaper mode**: call :meth:`start` to spawn a background daemon thread
      that waits on the queue and resolves futures via
      ``loop.call_soon_threadsafe``. Call :meth:`stop` to join the thread.

    Where threads cannot be started (Pyodide), :meth:`start` uses a task on the
    running event loop instead, which calls :meth:`pump` until stopped.
    """

    def __init__(self) -> None:
        self._raw = _RawAsyncIOQueue()
        self._counter = itertools.count(1)
        self._lock = threading.Lock()
        self._pending: dict[int, tuple[asyncio.Future[Any], asyncio.AbstractEventLoop, Any]] = {}
        self._stop_event = threading.Event()
        self._thread: threading.Thread | None = None
        self._task: asyncio.Task[None] | None = None

    @property
    def closed(self) -> bool:
        """Return ``True`` if the underlying queue has been closed."""
        return bool(self._raw.closed)

    @property
    def running(self) -> bool:
        """Return ``True`` if the background reaper thread or task is running."""
        if self._thread is not None:
            return self._thread.is_alive()
        task = self._task
        return task is not None and not task.done() and not task.get_loop().is_closed()

    def _allocate_token(
        self,
        loop: asyncio.AbstractEventLoop,
        keepalive: Any = None,
    ) -> tuple[int, asyncio.Future[Any]]:
        token = next(self._counter)
        future: asyncio.Future[Any] = loop.create_future()
        with self._lock:
            self._pending[token] = (future, loop, keepalive)
        return token, future

    def _discard_token(self, token: int) -> None:
        with self._lock:
            self._pending.pop(token, None)

    @staticmethod
    def _apply_outcome(future: asyncio.Future[Any], outcome: dict[str, Any]) -> None:
        if future.done():
            return
        result = outcome["result"]
        if result == "complete":
            task_type = outcome["type"]
            if task_type == "read":
                data = outcome["data"]
                future.set_result(b"" if data is None else data)
            elif task_type == "write":
                future.set_result(outcome["bytes_transferred"])
            else:
                future.set_result(None)
        elif result == "canceled":
            future.cancel()
        else:
            future.set_exception(SdlError(outcome["error"] or "async I/O operation failed"))

    def _dispatch(self, outcome: dict[str, Any], *, from_thread: bool) -> None:
        token = int(outcome["token"])
        with self._lock:
            entry = self._pending.pop(token, None)
        if entry is None:
            return
        future, loop, _keepalive = entry
        if from_thread:
            if not loop.is_closed():
                loop.call_soon_threadsafe(self._apply_outcome, future, outcome)
        else:
            self._apply_outcome(future, outcome)

    def pump(self) -> int:
        """Drain all currently completed operations without blocking.

        Returns the number of completions processed.
        """
        count = 0
        while True:
            outcome = self._raw.poll_result()
            if outcome is None:
                break
            self._dispatch(outcome, from_thread=False)
            count += 1
        return count

    def _reaper_loop(self) -> None:
        while not self._stop_event.is_set():
            if self._raw.closed:
                break
            try:
                outcome = self._raw.wait_result(50)
            except ValueError:
                break
            if outcome is not None:
                self._dispatch(outcome, from_thread=True)

    async def _poll_loop(self) -> None:
        # Leaves on its own once stop() drops the reference: cancelling makes
        # Pyodide's event loop print a traceback.
        while self._task is asyncio.current_task() and not self._raw.closed:
            self.pump()
            await asyncio.sleep(0.005)

    def start(self) -> None:
        """Start the background reaper (idempotent).

        Raises :class:`RuntimeError` if threads are unavailable and no event
        loop is running.
        """
        if self._raw.closed:
            raise ValueError("AsyncIOQueue is closed")
        if self.running:
            return
        self._stop_event.clear()
        thread = threading.Thread(
            target=self._reaper_loop,
            name="sdl3-asyncio-reaper",
            daemon=True,
        )
        try:
            thread.start()
        except RuntimeError:
            try:
                loop = asyncio.get_running_loop()
            except RuntimeError:
                raise RuntimeError(
                    "threads are unavailable: call start() inside a running event loop, "
                    "or call pump() yourself"
                ) from None
            self._thread = None
            self._task = loop.create_task(self._poll_loop())
        else:
            self._thread = thread

    def stop(self) -> None:
        """Stop the background reaper (idempotent)."""
        self._stop_event.set()
        thread = self._thread
        if thread is not None and thread is not threading.current_thread():
            thread.join()
        self._thread = None
        self._task = None

    def close(self) -> None:
        """Stop the reaper thread (if running) and destroy the queue."""
        self.stop()
        with self._lock:
            pending = list(self._pending.values())
            self._pending.clear()
        for future, loop, _keepalive in pending:
            if not loop.is_closed():
                loop.call_soon_threadsafe(future.cancel)
        self._raw.close()

    def __enter__(self) -> AsyncIOQueue:
        if self._raw.closed:
            raise ValueError("AsyncIOQueue is closed")
        return self

    def __exit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None:
        self.close()

    def __repr__(self) -> str:
        state = "closed" if self.closed else ("running" if self.running else "open")
        return f"<sdl3.asyncio.AsyncIOQueue {state}>"


class AsyncFile:
    """An asynchronously opened file handle supporting ``async with``."""

    def __init__(
        self,
        raw: _RawAsyncIO,
        queue: AsyncIOQueue,
        *,
        owns_queue: bool = False,
    ) -> None:
        self._raw = raw
        self._queue = queue
        self._owns_queue = owns_queue
        self._closed = False

    @property
    def size(self) -> int:
        """Return the total file size in bytes."""
        return int(self._raw.size)

    @property
    def closed(self) -> bool:
        """Return ``True`` if the file has been closed."""
        return self._closed

    async def read(self, offset: int, size: int) -> bytes:
        """Read ``size`` bytes starting at ``offset``."""
        if self._closed:
            raise ValueError("AsyncFile is closed")
        loop = asyncio.get_running_loop()
        token, future = self._queue._allocate_token(loop)
        try:
            self._raw.read_async(self._queue._raw, offset, size, token)
        except Exception:
            self._queue._discard_token(token)
            raise
        result: bytes = await future
        return result

    async def write(self, data: BufferLike, offset: int) -> int:
        """Write ``data`` starting at ``offset`` and return bytes transferred."""
        if self._closed:
            raise ValueError("AsyncFile is closed")
        loop = asyncio.get_running_loop()
        token, future = self._queue._allocate_token(loop, keepalive=data)
        try:
            self._raw.write_async(self._queue._raw, data, offset, token)
        except Exception:
            self._queue._discard_token(token)
            raise
        transferred: int = await future
        return transferred

    async def close(self) -> None:
        """Flush and close the file asynchronously (idempotent)."""
        if self._closed:
            return
        self._closed = True
        loop = asyncio.get_running_loop()
        token, future = self._queue._allocate_token(loop)
        try:
            self._raw.close_async(self._queue._raw, token)
        except Exception:
            self._queue._discard_token(token)
            if self._owns_queue:
                self._queue.close()
            raise
        try:
            await future
        finally:
            if self._owns_queue:
                self._queue.close()

    async def __aenter__(self) -> AsyncFile:
        if self._closed:
            raise ValueError("AsyncFile is closed")
        return self

    async def __aexit__(self, exc_type: Any, exc_val: Any, exc_tb: Any) -> None:
        await self.close()

    def __repr__(self) -> str:
        state = "closed" if self._closed else "open"
        return f"<sdl3.asyncio.AsyncFile {state}>"


async def load_file(path: PathLike, *, queue: AsyncIOQueue | None = None) -> bytes:
    """Read an entire file asynchronously and return its contents as ``bytes``.

    When ``queue`` is ``None``, a temporary :class:`AsyncIOQueue` with a
    background reaper thread is created for the duration of the call.
    """
    owns_queue = queue is None
    active_queue = AsyncIOQueue() if queue is None else queue
    try:
        if owns_queue:
            active_queue.start()
        loop = asyncio.get_running_loop()
        token, future = active_queue._allocate_token(loop)
        try:
            asyncio_load_file(active_queue._raw, path, token)
        except Exception:
            active_queue._discard_token(token)
            raise
        result: bytes = await future
        return result
    finally:
        if owns_queue:
            active_queue.close()


async def open(
    path: PathLike,
    mode: str = "r",
    *,
    queue: AsyncIOQueue | None = None,
) -> AsyncFile:
    """Open a file for asynchronous I/O.

    When ``queue`` is ``None``, a dedicated :class:`AsyncIOQueue` with a
    background reaper thread is created and closed along with the file.
    """
    owns_queue = queue is None
    active_queue = AsyncIOQueue() if queue is None else queue
    try:
        if owns_queue:
            active_queue.start()
        raw = _RawAsyncIO.open_async(path, mode)
    except Exception:
        if owns_queue:
            active_queue.close()
        raise
    return AsyncFile(raw, active_queue, owns_queue=owns_queue)


__all__ = [
    "AsyncFile",
    "AsyncIOQueue",
    "load_file",
    "open",
]
