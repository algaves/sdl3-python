"""Image loading and saving via SDL3_image (``sdl3.image``).

Loads images from files, memory or :class:`sdl3.IOStream` into
:class:`sdl3.Surface` objects or textures, reads animations and saves PNG, JPEG
and WEBP files. WEBP, AVIF, TIFF and JPEG XL need the matching
``PYSDL3_IMAGE_*`` build option.
"""

try:
    from . import Surface
    from . import image_load as load
    from . import image_load_animation as load_animation
    from . import image_load_bytes as load_bytes
    from . import image_load_io as load_io
    from . import image_load_texture as load_texture
    from . import image_load_texture_bytes as load_texture_bytes
    from . import image_load_texture_io as load_texture_io
    from . import image_save_jpg as save_jpg
    from . import image_save_png as save_png
    from . import image_save_webp as save_webp
except ImportError as exc:  # pragma: no cover - depends on build configuration
    raise ImportError(
        "sdl3.image is not available: this build of sdl3-python was configured without "
        "SDL3_image support"
    ) from exc

__all__ = [
    "Surface",
    "load",
    "load_animation",
    "load_bytes",
    "load_io",
    "load_texture",
    "load_texture_bytes",
    "load_texture_io",
    "save_jpg",
    "save_png",
    "save_webp",
]
