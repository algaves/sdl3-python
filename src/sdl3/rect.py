"""Geometry and color types mirroring SDL_rect.h and SDL_pixels.h (``sdl3.rect``).

``Point``, ``FPoint``, ``Rect``, ``FRect``, ``Color``, ``FColor`` and ``Vertex``
are immutable values to build and pass to the library. ``PointTuple``,
``FPointTuple``, ``RectTuple`` and ``ColorTuple`` are what the library returns:
real tuples, equal to plain ones, with named fields and the same methods.

Every function taking a rectangle, point or color also accepts a tuple, a list,
a dict or any object with the matching attributes; see the ``*Like`` aliases.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from typing import Any, Dict, Iterator, List, NamedTuple, Sequence, Tuple, Union

_HEX_COLOR = re.compile(r"#?([0-9a-fA-F]{3,4}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})")


def _values(obj: Any, names: tuple[str, ...], what: str) -> tuple[Any, ...]:
    """Return the named values of an object, dict or sequence, like the C parsers."""
    if isinstance(obj, dict):
        if set(obj) != set(names):
            raise ValueError(f"{what} must have exactly the keys {', '.join(names)}")
        return tuple(obj[name] for name in names)
    if all(hasattr(obj, name) for name in names):
        return tuple(getattr(obj, name) for name in names)
    values = tuple(obj)
    if len(values) != len(names):
        raise ValueError(f"{what} must have exactly {len(names)} values")
    return values


def _contains(rect: Any, point: Any) -> bool:
    x, y, w, h = rect
    if w <= 0 or h <= 0:
        return False
    px, py = _values(point, ("x", "y"), "point")
    return bool(x <= px < x + w and y <= py < y + h)


def _intersection(rect: Any, other: Any) -> tuple[Any, Any, Any, Any] | None:
    ax, ay, aw, ah = rect
    bx, by, bw, bh = _values(other, ("x", "y", "w", "h"), "rect")
    if aw <= 0 or ah <= 0 or bw <= 0 or bh <= 0:
        return None
    if not (ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah):
        return None
    x1, y1 = max(ax, bx), max(ay, by)
    x2, y2 = min(ax + aw, bx + bw), min(ay + ah, by + bh)
    return x1, y1, x2 - x1, y2 - y1


def _union(rect: Any, other: Any) -> tuple[Any, Any, Any, Any]:
    ax, ay, aw, ah = rect
    bx, by, bw, bh = _values(other, ("x", "y", "w", "h"), "rect")
    if aw <= 0 or ah <= 0:
        return bx, by, bw, bh
    if bw <= 0 or bh <= 0:
        return ax, ay, aw, ah
    x1, y1 = min(ax, bx), min(ay, by)
    x2, y2 = max(ax + aw, bx + bw), max(ay + ah, by + bh)
    return x1, y1, x2 - x1, y2 - y1


@dataclass(frozen=True)
class Point:
    """2D point with integer coordinates."""

    x: int = 0
    y: int = 0

    def __iter__(self) -> Iterator[int]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 2

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    def as_tuple(self) -> tuple[int, int]:
        """Return ``(x, y)``."""
        return (self.x, self.y)

    def as_dict(self) -> dict[str, int]:
        """Return ``{"x": x, "y": y}``."""
        return {"x": self.x, "y": self.y}


@dataclass(frozen=True)
class FPoint:
    """2D point with floating-point coordinates."""

    x: float = 0.0
    y: float = 0.0

    def __iter__(self) -> Iterator[float]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 2

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    def as_tuple(self) -> tuple[float, float]:
        """Return ``(x, y)``."""
        return (self.x, self.y)

    def as_dict(self) -> dict[str, float]:
        """Return ``{"x": x, "y": y}``."""
        return {"x": self.x, "y": self.y}


@dataclass(frozen=True)
class Rect:
    """Axis-aligned rectangle with integer coordinates."""

    x: int = 0
    y: int = 0
    w: int = 0
    h: int = 0

    def __iter__(self) -> Iterator[int]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 4

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    @property
    def center(self) -> FPoint:
        """Center of the rectangle."""
        return FPoint(self.x + self.w / 2.0, self.y + self.h / 2.0)

    def as_tuple(self) -> tuple[int, int, int, int]:
        """Return ``(x, y, w, h)``."""
        return (self.x, self.y, self.w, self.h)

    def as_dict(self) -> dict[str, int]:
        """Return the fields as a dict."""
        return {"x": self.x, "y": self.y, "w": self.w, "h": self.h}

    def contains(self, point: FPointLike) -> bool:
        """Return whether a point is inside; an empty rectangle contains nothing."""
        return _contains(self, point)

    def intersects(self, other: FRectLike) -> bool:
        """Return whether both rectangles overlap."""
        return _intersection(self, other) is not None

    def intersection(self, other: FRectLike) -> Rect | None:
        """Return the overlap, or None if there is none."""
        values = _intersection(self, other)
        return None if values is None else Rect(*values)

    def union(self, other: FRectLike) -> Rect:
        """Return the smallest rectangle covering both; empty ones are ignored."""
        if (self.w <= 0 or self.h <= 0) and isinstance(other, (Rect, FRect)):
            return other  # keeps the other rectangle's type
        return Rect(*_union(self, other))


@dataclass(frozen=True)
class FRect:
    """Axis-aligned rectangle with floating-point coordinates."""

    x: float = 0.0
    y: float = 0.0
    w: float = 0.0
    h: float = 0.0

    def __iter__(self) -> Iterator[float]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 4

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    @property
    def center(self) -> FPoint:
        """Center of the rectangle."""
        return FPoint(self.x + self.w / 2.0, self.y + self.h / 2.0)

    def as_tuple(self) -> tuple[float, float, float, float]:
        """Return ``(x, y, w, h)``."""
        return (self.x, self.y, self.w, self.h)

    def as_dict(self) -> dict[str, float]:
        """Return the fields as a dict."""
        return {"x": self.x, "y": self.y, "w": self.w, "h": self.h}

    def contains(self, point: FPointLike) -> bool:
        """Return whether a point is inside; an empty rectangle contains nothing."""
        return _contains(self, point)

    def intersects(self, other: FRectLike) -> bool:
        """Return whether both rectangles overlap."""
        return _intersection(self, other) is not None

    def intersection(self, other: FRectLike) -> FRect | None:
        """Return the overlap, or None if there is none."""
        values = _intersection(self, other)
        return None if values is None else FRect(*values)

    def union(self, other: FRectLike) -> FRect:
        """Return the smallest rectangle covering both; empty ones are ignored."""
        if (self.w <= 0 or self.h <= 0) and isinstance(other, (Rect, FRect)):
            return other  # keeps the other rectangle's type
        return FRect(*_union(self, other))


# __sdl3_color_max__ is the full-intensity value of a color type. The C parsers
# read it to convert between the 0..255 and the 0.0..1.0 scale.


@dataclass(frozen=True)
class Color:
    """RGBA color with components from 0 to 255; opaque by default."""

    __sdl3_color_max__ = 255

    r: int = 0
    g: int = 0
    b: int = 0
    a: int = 255

    def __iter__(self) -> Iterator[int]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 4

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    @classmethod
    def from_hex(cls, value: str) -> Color:
        """Parse ``RGB``, ``RGBA``, ``RRGGBB`` or ``RRGGBBAA``, with an optional ``#``."""
        match = _HEX_COLOR.fullmatch(value)
        if not match:
            raise ValueError(f"invalid hex color: {value!r}")
        digits = match.group(1)
        if len(digits) <= 4:  # noqa: PLR2004 - short form: one digit per component
            digits = "".join(digit * 2 for digit in digits)
        return cls(*bytes.fromhex(digits))

    def as_tuple(self) -> tuple[int, int, int, int]:
        """Return ``(r, g, b, a)``."""
        return (self.r, self.g, self.b, self.a)

    def as_dict(self) -> dict[str, int]:
        """Return the fields as a dict."""
        return {"r": self.r, "g": self.g, "b": self.b, "a": self.a}


@dataclass(frozen=True)
class FColor:
    """RGBA color with float components, 1.0 being full intensity; opaque by default."""

    __sdl3_color_max__ = 1

    r: float = 0.0
    g: float = 0.0
    b: float = 0.0
    a: float = 1.0

    def __iter__(self) -> Iterator[float]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 4

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    def as_tuple(self) -> tuple[float, float, float, float]:
        """Return ``(r, g, b, a)``."""
        return (self.r, self.g, self.b, self.a)

    def as_dict(self) -> dict[str, float]:
        """Return the fields as a dict."""
        return {"r": self.r, "g": self.g, "b": self.b, "a": self.a}


@dataclass(frozen=True)
class Vertex:
    """Vertex of :meth:`sdl3.Renderer.draw_geometry`.

    ``tex_coord`` is normalized (0.0 to 1.0) and required when drawing with a
    texture.
    """

    position: FPointLike
    color: FColorLike
    tex_coord: FPointLike | None = None

    def __iter__(self) -> Iterator[Any]:
        return iter(self.as_tuple())

    def __len__(self) -> int:
        return 3

    def __getitem__(self, index: Any) -> Any:
        return self.as_tuple()[index]

    def as_tuple(self) -> tuple[FPointLike, FColorLike, FPointLike | None]:
        """Return ``(position, color, tex_coord)``."""
        return (self.position, self.color, self.tex_coord)

    def as_dict(self) -> dict[str, Any]:
        """Return the fields as a dict."""
        return {"position": self.position, "color": self.color, "tex_coord": self.tex_coord}


# Returned by the C bindings in place of the plain tuples of earlier releases.
# str() keeps showing a plain tuple so that text built from them does not change.


class PointTuple(NamedTuple):
    """``(x, y)`` tuple of integers returned by the library."""

    x: int
    y: int

    def __str__(self) -> str:
        return tuple.__repr__(self)

    def as_tuple(self) -> tuple[int, int]:
        """Return a plain tuple."""
        return (self.x, self.y)

    def as_dict(self) -> dict[str, int]:
        """Return the fields as a dict."""
        return {"x": self.x, "y": self.y}


class FPointTuple(NamedTuple):
    """``(x, y)`` tuple of floats returned by the library."""

    x: float
    y: float

    def __str__(self) -> str:
        return tuple.__repr__(self)

    def as_tuple(self) -> tuple[float, float]:
        """Return a plain tuple."""
        return (self.x, self.y)

    def as_dict(self) -> dict[str, float]:
        """Return the fields as a dict."""
        return {"x": self.x, "y": self.y}


class RectTuple(NamedTuple):
    """``(x, y, w, h)`` tuple of integers returned by the library."""

    x: int
    y: int
    w: int
    h: int

    def __str__(self) -> str:
        return tuple.__repr__(self)

    @property
    def center(self) -> FPoint:
        """Center of the rectangle."""
        return FPoint(self.x + self.w / 2.0, self.y + self.h / 2.0)

    def as_tuple(self) -> tuple[int, int, int, int]:
        """Return a plain tuple."""
        return (self.x, self.y, self.w, self.h)

    def as_dict(self) -> dict[str, int]:
        """Return the fields as a dict."""
        return {"x": self.x, "y": self.y, "w": self.w, "h": self.h}

    def contains(self, point: FPointLike) -> bool:
        """Return whether a point is inside; an empty rectangle contains nothing."""
        return _contains(self, point)

    def intersects(self, other: FRectLike) -> bool:
        """Return whether both rectangles overlap."""
        return _intersection(self, other) is not None

    def intersection(self, other: FRectLike) -> RectTuple | None:
        """Return the overlap, or None if there is none."""
        values = _intersection(self, other)
        return None if values is None else RectTuple(*values)

    def union(self, other: FRectLike) -> RectTuple:
        """Return the smallest rectangle covering both; empty ones are ignored."""
        return RectTuple(*_union(self, other))


class ColorTuple(NamedTuple):
    """``(r, g, b, a)`` tuple of integers from 0 to 255 returned by the library."""

    r: int
    g: int
    b: int
    a: int

    __sdl3_color_max__ = 255

    def __str__(self) -> str:
        return tuple.__repr__(self)

    def as_tuple(self) -> tuple[int, int, int, int]:
        """Return a plain tuple."""
        return (self.r, self.g, self.b, self.a)

    def as_dict(self) -> dict[str, int]:
        """Return the fields as a dict."""
        return {"r": self.r, "g": self.g, "b": self.b, "a": self.a}


# Accepted inputs. The stubs are more precise: they also cover any object with
# the matching attributes.
_Ints = Union[Sequence[int], Dict[str, int]]
_Floats = Union[Sequence[float], Dict[str, float], Dict[str, int]]
PointLike = Union[Point, _Ints]
FPointLike = Union[Point, FPoint, _Floats]
RectLike = Union[Rect, _Ints]
FRectLike = Union[Rect, FRect, _Floats]
ColorLike = Union[Color, FColor, _Ints]
FColorLike = Union[Color, FColor, _Floats]
VertexLike = Union[Vertex, Tuple[Any, ...], List[Any], Dict[str, Any]]


__all__: list[str] = [
    "Color",
    "ColorLike",
    "ColorTuple",
    "FColor",
    "FColorLike",
    "FPoint",
    "FPointLike",
    "FPointTuple",
    "FRect",
    "FRectLike",
    "Point",
    "PointLike",
    "PointTuple",
    "Rect",
    "RectLike",
    "RectTuple",
    "Vertex",
    "VertexLike",
]
