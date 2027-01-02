"""Pythonic bindings for SDL3 timers and wall-clock time."""

from __future__ import annotations

import math
from collections import deque
from contextlib import contextmanager
from datetime import datetime, timezone
from typing import TYPE_CHECKING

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

if TYPE_CHECKING:
    from collections.abc import Iterator

_NS = 1_000_000_000
_FPS_WINDOW = 60  # frames averaged by Clock.fps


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


class Clock:
    """Limit and measure the frame rate with integer nanosecond timing.

    Call :meth:`tick` once per frame. The first call only starts the clock and
    returns 0.0. With a ``target_fps``, frames are scheduled on a fixed grid, so
    rounding and oversleeping do not accumulate; a frame that is more than one
    period late restarts the grid instead of being caught up.

    ``precise`` sleeps with :func:`delay_precise`, otherwise :func:`delay_ns`.
    ``max_dt`` caps the returned delta in seconds (``None`` for no cap); the
    FPS figures always use the real frame time.
    """

    def __init__(
        self,
        target_fps: float | None = None,
        max_dt: float | None = 0.25,
        precise: bool = True,
    ) -> None:
        if max_dt is not None and not max_dt > 0:
            raise ValueError("max_dt must be None or greater than 0")
        self._max_dt = max_dt
        self._precise = precise
        self._last: int | None = None  # end of the previous frame
        self._anchor = 0  # origin of the frame grid
        self._frames_since_anchor = 0
        self._durations: deque[int] = deque(maxlen=_FPS_WINDOW)
        self._elapsed = 0
        self._dt = 0.0
        self._frame_count = 0
        self._target_fps: float | None = None
        self.target_fps = target_fps

    @property
    def target_fps(self) -> float | None:
        """Frame rate limit, or ``None`` for no limit."""
        return self._target_fps

    @target_fps.setter
    def target_fps(self, value: float | None) -> None:
        if value is not None and not (value > 0 and math.isfinite(value)):
            raise ValueError("target_fps must be None or a finite number greater than 0")
        if value != self._target_fps:
            self._target_fps = value
            self._anchor = self._last or 0
            self._frames_since_anchor = 0

    def tick(self) -> float:
        """End a frame: sleep if needed and return its length in seconds."""
        now = ticks_ns()
        if self._last is None:
            self._last = self._anchor = now
            return 0.0
        if self._target_fps is not None:
            self._wait(now, self._target_fps)
            now = ticks_ns()
        # SDL_Quit() restarts the tick counter, so time can go backwards.
        self._elapsed = max(now - self._last, 0)
        self._last = now
        if self._elapsed:
            self._durations.append(self._elapsed)
        self._frame_count += 1
        self._dt = self._elapsed / _NS
        if self._max_dt is not None:
            self._dt = min(self._dt, self._max_dt)
        return self._dt

    def _wait(self, now: int, fps: float) -> None:
        period = _NS / fps
        self._frames_since_anchor += 1
        # Computed from the anchor each time: adding a rounded period would drift.
        wait = self._anchor + round(self._frames_since_anchor * _NS / fps) - now
        if wait < -period or wait > 2 * period:
            self._anchor = now
            self._frames_since_anchor = 0
        elif wait > 0:
            (delay_precise if self._precise else delay_ns)(wait)

    @contextmanager
    def frame(self) -> Iterator[Clock]:
        """Run one frame in a ``with`` block and :meth:`tick` when it ends.

        Inside the block, :attr:`dt` is the length of the previous frame. A
        block that raises does not tick.
        """
        if self._last is None:
            self.tick()
        yield self
        self.tick()

    @property
    def dt(self) -> float:
        """Length of the last frame in seconds, capped at ``max_dt``."""
        return self._dt

    @property
    def fps(self) -> float:
        """Frame rate averaged over the last 60 frames."""
        total = sum(self._durations)
        return len(self._durations) * _NS / total if total else 0.0

    @property
    def raw_fps(self) -> float:
        """Frame rate of the last frame alone."""
        return _NS / self._elapsed if self._elapsed else 0.0

    @property
    def frame_count(self) -> int:
        """Number of frames completed."""
        return self._frame_count

    def __repr__(self) -> str:
        return f"<Clock target_fps={self._target_fps} fps={self.fps:.1f}>"


FPSManager = Clock


__all__: list[str] = [
    "Clock",
    "FPSManager",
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
