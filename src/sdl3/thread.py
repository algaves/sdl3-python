"""Pythonic bindings for SDL3 threads, mutexes, and atomics."""

from __future__ import annotations

from enum import IntEnum
from typing import TYPE_CHECKING

from . import (
    THREAD_PRIORITY_HIGH,
    THREAD_PRIORITY_LOW,
    THREAD_PRIORITY_NORMAL,
    THREAD_PRIORITY_TIME_CRITICAL,
    thread_current_id,
    thread_set_priority,
)
from . import NativeAtomicInt as _NativeAtomicInt
from . import NativeMutex as _NativeMutex

if TYPE_CHECKING:
    from types import TracebackType


class ThreadPriority(IntEnum):
    """Thread scheduling priority levels."""

    LOW = THREAD_PRIORITY_LOW
    NORMAL = THREAD_PRIORITY_NORMAL
    HIGH = THREAD_PRIORITY_HIGH
    TIME_CRITICAL = THREAD_PRIORITY_TIME_CRITICAL


def current_thread_id() -> int:
    """Return the unique identifier for the current thread."""
    return thread_current_id()


def set_current_thread_priority(priority: ThreadPriority | int) -> bool:
    """Set the priority of the current thread."""
    return bool(thread_set_priority(int(priority)))


class Mutex:
    """SDL3 recursive mutex wrapper."""

    def __init__(self) -> None:
        self._raw = _NativeMutex()

    def lock(self) -> None:
        """Lock the mutex, blocking if already held by another thread."""
        self._raw.lock()

    def try_lock(self) -> bool:
        """Try to lock the mutex without blocking."""
        return bool(self._raw.try_lock())

    def unlock(self) -> None:
        """Unlock the mutex."""
        self._raw.unlock()

    def __enter__(self) -> Mutex:
        self.lock()
        return self

    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None:
        self.unlock()


class AtomicInt:
    """SDL3 atomic integer wrapper."""

    def __init__(self, value: int = 0) -> None:
        self._raw = _NativeAtomicInt(value)

    def get(self) -> int:
        """Atomically read the current value."""
        return int(self._raw.get())

    def set(self, value: int) -> int:
        """Atomically set the value and return the previous value."""
        return int(self._raw.set(value))

    def add(self, value: int) -> int:
        """Atomically add ``value`` and return the previous value."""
        return int(self._raw.add(value))

    def compare_and_swap(self, oldval: int, newval: int) -> bool:
        """Atomically replace ``oldval`` with ``newval`` if equal."""
        return bool(self._raw.compare_and_swap(oldval, newval))

    def __repr__(self) -> str:
        return f"AtomicInt({self.get()})"


__all__: list[str] = [
    "AtomicInt",
    "Mutex",
    "ThreadPriority",
    "current_thread_id",
    "set_current_thread_priority",
]
