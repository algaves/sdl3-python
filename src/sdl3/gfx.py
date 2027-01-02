"""2D shapes and surface rotation via SDL3_gfx (``sdl3.gfx``).

This optional module is only present when sdl3-python was built with
``-DPYSDL3_WITH_GFX=ON``. SDL3_gfx is a community port of SDL_gfx, not an
official SDL library.
"""

from __future__ import annotations

try:
    from . import gfx_aa_line as aa_line
    from . import gfx_arc as arc
    from . import gfx_bezier as bezier
    from . import gfx_circle as circle
    from . import gfx_ellipse as ellipse
    from . import gfx_filled_circle as filled_circle
    from . import gfx_filled_ellipse as filled_ellipse
    from . import gfx_pie as pie
    from . import gfx_polygon as polygon
    from . import gfx_rotozoom as rotozoom
    from . import gfx_rounded_rect as rounded_rect
    from . import gfx_shrink as shrink
    from . import gfx_thick_line as thick_line
    from . import gfx_zoom as zoom
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.gfx is not available: this build of sdl3-python was configured "
        "without SDL3_gfx support (rebuild with -DPYSDL3_WITH_GFX=ON)"
    ) from exc

from .timer import Clock


class FPSManager(Clock):
    """Frame rate limiter: a :class:`sdl3.timer.Clock` with a default target.

    Call :meth:`delay` once per frame. It does not use the SDL3_gfx frame rate
    functions.
    """

    def __init__(
        self,
        target: float | None = 60,
        max_dt: float | None = 0.25,
        precise: bool = True,
    ) -> None:
        super().__init__(target, max_dt, precise)

    def delay(self) -> float:
        """Sleep until the next frame is due and return the frame time in seconds."""
        return self.tick()

    def __repr__(self) -> str:
        return f"<FPSManager target_fps={self.target_fps} fps={self.fps:.1f}>"


__all__ = [
    "FPSManager",
    "aa_line",
    "arc",
    "bezier",
    "circle",
    "ellipse",
    "filled_circle",
    "filled_ellipse",
    "pie",
    "polygon",
    "rotozoom",
    "rounded_rect",
    "shrink",
    "thick_line",
    "zoom",
]
