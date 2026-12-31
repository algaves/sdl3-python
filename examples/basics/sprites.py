"""Sprites: animate a 4-frame sprite atlas loaded with sdl3.image.

The atlas is one 128x32 PNG (four 32x32 frames). The sprite bounces around
the window while the frame advances. Press Esc or close the window to quit.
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

SHEET = Path(__file__).resolve().parent.parent / "assets" / "sprites" / "sheet.png"
FRAME_W = 32
FRAME_H = 32
FRAMES = 4
DISPLAY_SIZE = 72


def main() -> None:
    sdl3.init()
    try:
        window = sdl3.Window("sdl3-python sprites", 640, 400)
        renderer = sdl3.Renderer(window)
        try:
            sheet = sdl_image.load_texture(renderer, str(SHEET))
            try:
                width, height = window.size
                x, y = 40.0, 80.0
                vx, vy = 190.0, 140.0
                frame = 0
                frame_timer = 0.0
                last = time.perf_counter()
                running = True
                while running:
                    now = time.perf_counter()
                    dt = min(now - last, 0.05)
                    last = now

                    for event in sdl3.poll_events():
                        if event.type == sdl3.EVENT_QUIT or (
                            event.type == sdl3.EVENT_KEY_DOWN and event.key == sdl3.SDLK_ESCAPE
                        ):
                            running = False

                    width, height = window.size
                    x += vx * dt
                    y += vy * dt
                    if x < 0.0 or x + DISPLAY_SIZE > width:
                        vx = -vx
                        x = max(0.0, min(x, width - DISPLAY_SIZE))
                    if y < 0.0 or y + DISPLAY_SIZE > height:
                        vy = -vy
                        y = max(0.0, min(y, height - DISPLAY_SIZE))

                    frame_timer += dt
                    if frame_timer >= 0.12:
                        frame_timer = 0.0
                        frame = (frame + 1) % FRAMES

                    renderer.draw_color = (20, 24, 34)
                    renderer.clear()
                    src = (float(frame * FRAME_W), 0.0, float(FRAME_W), float(FRAME_H))
                    renderer.draw_texture(sheet, x, y, w=DISPLAY_SIZE, h=DISPLAY_SIZE, src=src)
                    renderer.present()
                    time.sleep(0.016)
            finally:
                sheet.close()
        finally:
            renderer.close()
            window.close()
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
