"""Keyboard input: held-key polling with get_keyboard_state() plus key events.

Move the square with WASD or the arrow keys. Every key press is printed with
its key code, scancode and modifiers. Quit with Esc or the window close button.
Set SDL_VIDEODRIVER=dummy (in the environment) when no display is available.
"""

import time

import sdl3

SQUARE = 64
SPEED = 260.0  # pixels per second


def main() -> None:
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)
    try:
        with sdl3.Window("py-sdl3 keyboard", 640, 480, sdl3.WINDOW_RESIZABLE) as window:
            with sdl3.Renderer(window) as renderer:
                width, height = 640.0, 480.0
                x, y = 288.0, 208.0
                previous = time.perf_counter()
                running = True

                while running:
                    for event in sdl3.poll_events():
                        if event.type == sdl3.EVENT_QUIT:
                            running = False
                        elif event.type == sdl3.EVENT_KEY_DOWN:
                            print(
                                f"key down   key={event.key} "
                                f"scancode={event.scancode} mod={event.mod}"
                            )
                            if event.key == sdl3.SDLK_ESCAPE:
                                running = False
                        elif event.type == sdl3.EVENT_KEY_UP:
                            print(
                                f"key up     key={event.key} "
                                f"scancode={event.scancode} mod={event.mod}"
                            )

                    sdl3.pump_events()
                    held = sdl3.get_keyboard_state()
                    now = time.perf_counter()
                    dt = min(now - previous, 0.05)
                    previous = now
                    width, height = map(float, window.size)

                    if sdl3.SDLK_A in held or sdl3.SDLK_LEFT in held:
                        x -= SPEED * dt
                    if sdl3.SDLK_D in held or sdl3.SDLK_RIGHT in held:
                        x += SPEED * dt
                    if sdl3.SDLK_W in held or sdl3.SDLK_UP in held:
                        y -= SPEED * dt
                    if sdl3.SDLK_S in held or sdl3.SDLK_DOWN in held:
                        y += SPEED * dt
                    x = max(0.0, min(x, width - SQUARE))
                    y = max(0.0, min(y, height - SQUARE))

                    window.title = f"py-sdl3 keyboard ({len(held)} held)"
                    renderer.draw_color = (20, 24, 32)
                    renderer.clear()
                    renderer.draw_color = (255, 0, 0)
                    renderer.fill_rect(x, y, float(SQUARE), float(SQUARE))
                    renderer.present()
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
