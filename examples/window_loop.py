"""Minimal resizable window loop; set SDL_VIDEODRIVER=dummy if no display is available."""

import os
import time

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")

import sdl3

SDLK_ESCAPE = 27


def main() -> None:
    sdl3.init()
    try:
        with sdl3.Window("py-sdl3", 640, 480, sdl3.WINDOW_RESIZABLE) as window, sdl3.Renderer(
            window
        ) as renderer:
            running = True
            while running:
                event = sdl3.poll_event()
                if event is not None and (
                    event.type == sdl3.EVENT_QUIT
                    or (event.type == sdl3.EVENT_KEY_DOWN and event.key == SDLK_ESCAPE)
                ):
                    running = False
                renderer.set_draw_color(0, 0, 0)
                renderer.clear(0, 0, 0)
                renderer.set_draw_color(255, 0, 0)
                renderer.fill_rect(50, 50, 100, 100)
                renderer.present()
                time.sleep(0.016)
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
