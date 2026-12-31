"""Text: render TrueType text with sdl3.ttf.

Shows Font properties, measure(), Font.size/style changes, and rendering a
blended text Surface into a Texture. Press Esc or close the window to quit.
Set SDL_VIDEODRIVER=dummy when no display is available.
"""

from __future__ import annotations

import time
from pathlib import Path

import sdl3

try:
    from sdl3 import ttf
except ImportError as exc:
    print(f"sdl3.ttf is not available in this build: {exc}")
    raise SystemExit(0) from exc

FONT = Path(__file__).resolve().parent.parent / "assets" / "fonts" / "NotoSans-Regular.ttf"
MESSAGE = "Hello from sdl3.ttf!"


def main() -> None:
    sdl3.init()
    try:
        window = sdl3.Window("sdl3-python text", 640, 240)
        renderer = sdl3.Renderer(window)
        try:
            with ttf.Font(str(FONT), 32) as font:
                print(f"font size={font.size}, style={font.style}, measure={font.measure(MESSAGE)}")
                font.style = ttf.TTF_STYLE_BOLD
                surface = font.render_text(MESSAGE, (245, 245, 250))
                try:
                    print(
                        f"bold text surface: {surface.width}x{surface.height}, "
                        f"size={font.size}, style={font.style}"
                    )
                    texture = renderer.create_texture_from_surface(surface)
                finally:
                    surface.close()
                try:
                    width, height = texture.size
                    running = True
                    while running:
                        for event in sdl3.poll_events():
                            if event.type == sdl3.EVENT_QUIT or (
                                event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.SDLK_ESCAPE
                            ):
                                running = False
                        renderer.draw_color = (24, 28, 40)
                        renderer.clear()
                        win_w, win_h = window.size
                        renderer.draw_texture(texture, (win_w - width) / 2, (win_h - height) / 2)
                        renderer.present()
                        time.sleep(0.016)
                finally:
                    texture.close()
        finally:
            renderer.close()
            window.close()
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
