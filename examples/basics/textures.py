"""Textures: load PNG, JPEG, SVG and GIF files with sdl3.image.

Each image is loaded into a Surface, converted to a Texture with the
renderer, and drawn side by side. Press Esc or close the window to quit.
Set SDL_VIDEODRIVER=dummy when no display is available.
"""

from __future__ import annotations

import time
from pathlib import Path

import sdl3

try:
    from sdl3 import image as sdl_image
except ImportError as exc:
    print(f"sdl3.image is not available in this build: {exc}")
    raise SystemExit(0) from exc

ASSETS = Path(__file__).resolve().parent.parent / "assets" / "textures"
FILES = ["checker.png", "photo.jpg", "gradient.svg", "badge.gif"]


def main() -> None:
    sdl3.init()
    try:
        window = sdl3.Window("sdl3-python textures", 640, 240)
        renderer = sdl3.Renderer(window)
        surfaces = []
        textures = []
        try:
            for name in FILES:
                path = ASSETS / name
                surface = sdl_image.load(str(path))
                surfaces.append(surface)
                print(
                    f"{name}: {surface.width}x{surface.height}, "
                    f"pitch {surface.pitch}, format {surface.format}"
                )
                textures.append(renderer.create_texture_from_surface(surface))

            running = True
            while running:
                for event in sdl3.poll_events():
                    if event.type == sdl3.EVENT_QUIT or (
                        event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.SDLK_ESCAPE
                    ):
                        running = False

                renderer.draw_color = (18, 20, 28)
                renderer.clear()
                for i, texture in enumerate(textures):
                    renderer.draw_texture(texture, 40 + i * 140, 70, w=120, h=120)
                renderer.present()
                time.sleep(0.016)
        finally:
            for texture in textures:
                texture.close()
            for surface in surfaces:
                surface.close()
            renderer.close()
            window.close()
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
