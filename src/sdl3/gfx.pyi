from __future__ import annotations

from collections.abc import Iterable

from . import Renderer, Surface
from .rect import ColorLike as _ColorLike
from .rect import FPointLike as _FPointLike
from .rect import FRectLike as _FRectLike
from .timer import Clock

def aa_line(
    renderer: Renderer, start: _FPointLike, end: _FPointLike, color: _ColorLike
) -> None: ...
def thick_line(
    renderer: Renderer, start: _FPointLike, end: _FPointLike, width: float, color: _ColorLike
) -> None: ...
def circle(
    renderer: Renderer, x: float, y: float, radius: float, color: _ColorLike, *, aa: bool = False
) -> None: ...
def filled_circle(
    renderer: Renderer, x: float, y: float, radius: float, color: _ColorLike
) -> None: ...
def ellipse(
    renderer: Renderer,
    x: float,
    y: float,
    rx: float,
    ry: float,
    color: _ColorLike,
    *,
    aa: bool = False,
) -> None: ...
def filled_ellipse(
    renderer: Renderer, x: float, y: float, rx: float, ry: float, color: _ColorLike
) -> None: ...
def arc(
    renderer: Renderer, x: float, y: float, radius: float, start: int, end: int, color: _ColorLike
) -> None: ...
def pie(
    renderer: Renderer,
    x: float,
    y: float,
    radius: float,
    start: int,
    end: int,
    color: _ColorLike,
    *,
    filled: bool = False,
) -> None: ...
def rounded_rect(
    renderer: Renderer, rect: _FRectLike, radius: float, color: _ColorLike, *, filled: bool = False
) -> None: ...
def polygon(
    renderer: Renderer,
    points: Iterable[_FPointLike],
    color: _ColorLike,
    *,
    filled: bool = False,
    aa: bool = False,
) -> None: ...
def bezier(
    renderer: Renderer, points: Iterable[_FPointLike], steps: int, color: _ColorLike
) -> None: ...
def rotozoom(surface: Surface, angle: float, zoom: float = 1.0, smooth: bool = True) -> Surface: ...
def zoom(surface: Surface, zoom_x: float, zoom_y: float, smooth: bool = True) -> Surface: ...
def shrink(surface: Surface, factor_x: int, factor_y: int) -> Surface: ...

class FPSManager(Clock):
    def __init__(
        self,
        target: float | None = 60,
        max_dt: float | None = 0.25,
        precise: bool = True,
    ) -> None: ...
    def delay(self) -> float: ...
