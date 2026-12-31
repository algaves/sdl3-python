"""Hello world: a resizable window with a red square.

Quit with Esc or the window close button. Set SDL_VIDEODRIVER=dummy (in the
environment) when no display is available.
"""

import time

import sdl3


def main() -> None:
    sdl3.init()
    try:
        window = sdl3.Window("Hello world from SDL3!", 640, 480, sdl3.WINDOW_RESIZABLE)
        renderer = sdl3.Renderer(window)
        try:
            running = True
            while running:
                for event in sdl3.poll_events():
                    if event.type == sdl3.EVENT_QUIT or (
                        event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.SDLK_ESCAPE
                    ):
                        running = False

                renderer.draw_color = (0, 0, 0)
                renderer.clear()
                renderer.draw_color = (255, 0, 0)
                renderer.fill_rect(50, 50, 100, 100)
                renderer.present()
                time.sleep(0.016)
        finally:
            renderer.close()
            window.close()
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
