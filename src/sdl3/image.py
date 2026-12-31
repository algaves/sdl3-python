"""Image loading and saving via SDL3_image (``sdl3.image``).

Loads PNG, JPEG, SVG and GIF files into :class:`sdl3.Surface` objects or
directly into textures for a :class:`sdl3.Renderer`.
"""

try:
    from . import Surface
    from . import image_load as load
    from . import image_load_texture as load_texture
    from . import image_save_png as save_png
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.image is not available: this build of sdl3-python was configured without "
        "SDL3_image support"
    ) from exc

__all__ = ["Surface", "load", "load_texture", "save_png"]
