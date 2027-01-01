"""Pythonic bindings for SDL3 timers and wall-clock time."""

from __future__ import annotations

from datetime import datetime, timezone

from . import (
    timer_delay,
    timer_delay_ns,
    timer_delay_precise,
    timer_now_ns,
    timer_perf_counter,
    timer_perf_frequency,
    timer_ticks,
    timer_ticks_ns,
)


def ticks() -> int:
    """Return milliseconds since SDL library initialization."""
    return timer_ticks()


def ticks_ns() -> int:
    """Return nanoseconds since SDL library initialization."""
    return timer_ticks_ns()


def perf_counter() -> int:
    """Return the current value of the high-resolution counter."""
    return timer_perf_counter()


def perf_frequency() -> int:
    """Return the count per second of the high-resolution counter."""
    return timer_perf_frequency()


def delay(ms: int) -> None:
    """Sleep for at least ``ms`` milliseconds."""
    timer_delay(ms)


def delay_ns(ns: int) -> None:
    """Sleep for at least ``ns`` nanoseconds."""
    timer_delay_ns(ns)


def delay_precise(ns: int) -> None:
    """Sleep precisely for ``ns`` nanoseconds."""
    timer_delay_precise(ns)


def now_ns() -> int:
    """Return the current wall-clock time in nanoseconds since the Unix epoch."""
    return timer_now_ns()


def to_datetime(ns: int) -> datetime:
    """Convert an SDL wall-clock nanosecond timestamp to a UTC ``datetime``."""
    seconds, rem_ns = divmod(ns, 1_000_000_000)
    return datetime.fromtimestamp(seconds + rem_ns / 1_000_000_000, tz=timezone.utc)


__all__: list[str] = [
    "delay",
    "delay_ns",
    "delay_precise",
    "now_ns",
    "perf_counter",
    "perf_frequency",
    "ticks",
    "ticks_ns",
    "to_datetime",
]
