"""Pure Python geometry primitives mirroring SDL3 rect types (SDL_rect.h)."""

from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Point:
    """2D point with integer coordinates."""

    x: int = 0
    y: int = 0

    def as_tuple(self) -> tuple[int, int]:
        return (self.x, self.y)


@dataclass(frozen=True)
class FPoint:
    """2D point with floating-point coordinates."""

    x: float = 0.0
    y: float = 0.0

    def as_tuple(self) -> tuple[float, float]:
        return (self.x, self.y)


@dataclass(frozen=True)
class Rect:
    """Axis-aligned rectangle with integer coordinates."""

    x: int = 0
    y: int = 0
    w: int = 0
    h: int = 0

    @property
    def center(self) -> FPoint:
        return FPoint(self.x + self.w / 2.0, self.y + self.h / 2.0)

    def as_tuple(self) -> tuple[int, int, int, int]:
        return (self.x, self.y, self.w, self.h)

    def contains(self, point: Point | FPoint) -> bool:
        if self.w <= 0 or self.h <= 0:
            return False
        return (self.x <= point.x < self.x + self.w) and (self.y <= point.y < self.y + self.h)

    def intersects(self, other: Rect) -> bool:
        if self.w <= 0 or self.h <= 0 or other.w <= 0 or other.h <= 0:
            return False
        return (
            self.x < other.x + other.w
            and other.x < self.x + self.w
            and self.y < other.y + other.h
            and other.y < self.y + self.h
        )

    def intersection(self, other: Rect) -> Rect | None:
        if not self.intersects(other):
            return None
        x1 = max(self.x, other.x)
        y1 = max(self.y, other.y)
        x2 = min(self.x + self.w, other.x + other.w)
        y2 = min(self.y + self.h, other.y + other.h)
        if x2 <= x1 or y2 <= y1:
            return None
        return Rect(x1, y1, x2 - x1, y2 - y1)

    def union(self, other: Rect) -> Rect:
        if self.w <= 0 or self.h <= 0:
            return other
        if other.w <= 0 or other.h <= 0:
            return self
        x1 = min(self.x, other.x)
        y1 = min(self.y, other.y)
        x2 = max(self.x + self.w, other.x + other.w)
        y2 = max(self.y + self.h, other.y + other.h)
        return Rect(x1, y1, x2 - x1, y2 - y1)


@dataclass(frozen=True)
class FRect:
    """Axis-aligned rectangle with floating-point coordinates."""

    x: float = 0.0
    y: float = 0.0
    w: float = 0.0
    h: float = 0.0

    @property
    def center(self) -> FPoint:
        return FPoint(self.x + self.w / 2.0, self.y + self.h / 2.0)

    def as_tuple(self) -> tuple[float, float, float, float]:
        return (self.x, self.y, self.w, self.h)

    def contains(self, point: Point | FPoint) -> bool:
        if self.w <= 0.0 or self.h <= 0.0:
            return False
        return (self.x <= point.x < self.x + self.w) and (self.y <= point.y < self.y + self.h)

    def intersects(self, other: FRect) -> bool:
        if self.w <= 0.0 or self.h <= 0.0 or other.w <= 0.0 or other.h <= 0.0:
            return False
        return (
            self.x < other.x + other.w
            and other.x < self.x + self.w
            and self.y < other.y + other.h
            and other.y < self.y + self.h
        )

    def intersection(self, other: FRect) -> FRect | None:
        if not self.intersects(other):
            return None
        x1 = max(self.x, other.x)
        y1 = max(self.y, other.y)
        x2 = min(self.x + self.w, other.x + other.w)
        y2 = min(self.y + self.h, other.y + other.h)
        if x2 <= x1 or y2 <= y1:
            return None
        return FRect(x1, y1, x2 - x1, y2 - y1)

    def union(self, other: FRect) -> FRect:
        if self.w <= 0.0 or self.h <= 0.0:
            return other
        if other.w <= 0.0 or other.h <= 0.0:
            return self
        x1 = min(self.x, other.x)
        y1 = min(self.y, other.y)
        x2 = max(self.x + self.w, other.x + other.w)
        y2 = max(self.y + self.h, other.y + other.h)
        return FRect(x1, y1, x2 - x1, y2 - y1)


__all__: list[str] = [
    "FPoint",
    "FRect",
    "Point",
    "Rect",
]
