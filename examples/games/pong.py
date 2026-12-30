"""Pong: a complete playable game built only on py-sdl3's core API.

Single player against a simple paddle AI.

Controls:
    W / S            move the paddle
    Space            serve / pause / resume; restart after game over
    R                reset the match
    Esc              quit

The match is played to 7 points; sound falls back silently when no audio
device is available. Set SDL_VIDEODRIVER=dummy / SDL_AUDIODRIVER=dummy (in
the environment) when no devices are available.
"""

from __future__ import annotations

import math
import struct
import time

import sdl3

TARGET_SCORE = 7

FIELD_W, FIELD_H = 800.0, 600.0
PADDLE_W, PADDLE_H = 14.0, 90.0
PADDLE_MARGIN = 24.0
BALL_SIZE = 14.0
PADDLE_SPEED = 420.0
BALL_START_SPEED = 340.0
BALL_RAMP = 26.0
BALL_MAX_SPEED = 780.0
AI_MAX_SPEED = 330.0
AI_DEADZONE = 6.0
MAX_HIT_ANGLE = math.radians(60.0)
SERVE_DELAY = 0.6
PHYSICS_STEP = 1.0 / 120.0

COLOR_BG = (10, 12, 20)
COLOR_FG = (235, 235, 235)
COLOR_DIM = (70, 78, 95)

# 3x5 block digits used to draw the score without any font assets.
DIGITS: dict[str, tuple[str, ...]] = {
    "0": ("111", "101", "101", "101", "111"),
    "1": ("010", "110", "010", "010", "111"),
    "2": ("111", "001", "111", "100", "111"),
    "3": ("111", "001", "111", "001", "111"),
    "4": ("101", "101", "111", "001", "001"),
    "5": ("111", "100", "111", "001", "111"),
    "6": ("111", "100", "111", "101", "111"),
    "7": ("111", "001", "001", "001", "001"),
    "8": ("111", "101", "111", "101", "111"),
    "9": ("111", "101", "111", "001", "111"),
}

BEEP_PADDLE_HZ = 620.0
BEEP_WALL_HZ = 330.0
BEEP_SCORE_HZ = 180.0


class Beeper:
    """Queues short synthesized sine beeps through the core AudioDevice."""

    def __init__(self, enabled: bool) -> None:
        self.device: sdl3.AudioDevice | None = None
        if not enabled:
            return
        try:
            self.device = sdl3.AudioDevice(freq=44100, format=sdl3.AUDIO_S16SYS, channels=2)
        except (sdl3.SdlError, ValueError):
            self.device = None

    def beep(self, freq: float, seconds: float = 0.07, volume: float = 0.35) -> None:
        if self.device is None:
            return
        rate = self.device.frequency
        frames = int(rate * seconds)
        chunk = bytearray()
        for i in range(frames):
            fade = 1.0 - 0.35 * (i / max(1, frames - 1))
            value = int(volume * fade * math.sin(2.0 * math.pi * freq * i / rate) * 32767.0)
            chunk += struct.pack("<hh", value, value)
        try:
            self.device.queue(bytes(chunk))
        except ValueError:  # device closed underneath us; stay silent
            self.device = None

    def close(self) -> None:
        if self.device is not None:
            self.device.close()
            self.device = None


class GameState:
    """Mutable match state; positions are in logical field coordinates."""

    def __init__(self) -> None:
        self.ball_x = FIELD_W / 2 - BALL_SIZE / 2
        self.ball_y = FIELD_H / 2 - BALL_SIZE / 2
        self.ball_vx = 0.0
        self.ball_vy = 0.0
        self.left_y = FIELD_H / 2 - PADDLE_H / 2
        self.right_y = FIELD_H / 2 - PADDLE_H / 2
        self.score_left = 0
        self.score_right = 0
        self.serving = True
        self.serve_timer = 0.0
        self.serve_dir = 1.0  # 1.0 serves right, -1.0 serves left
        self.paused = False
        self.game_over = False
        self.winner = 0
        self.speed = BALL_START_SPEED


def reset_match(state: GameState) -> None:
    state.score_left = 0
    state.score_right = 0
    state.game_over = False
    state.winner = 0
    state.paused = False
    start_serve(state, serve_dir=-1.0)


def start_serve(state: GameState, serve_dir: float) -> None:
    state.ball_x = FIELD_W / 2 - BALL_SIZE / 2
    state.ball_y = FIELD_H / 2 - BALL_SIZE / 2
    state.ball_vx = 0.0
    state.ball_vy = 0.0
    state.serving = True
    state.serve_timer = SERVE_DELAY
    state.serve_dir = serve_dir
    state.speed = BALL_START_SPEED


def launch_ball_toward(state: GameState, direction: float) -> None:
    state.serve_dir = direction
    angle = (2.0 * ((state.ball_y + BALL_SIZE / 2) / FIELD_H) - 1.0) * math.radians(30.0)
    state.ball_vx = state.speed * math.cos(angle) * direction
    state.ball_vy = state.speed * math.sin(angle)
    state.serving = False


def hit_paddle(state: GameState, paddle_edge_x: float, paddle_y: float, direction: float) -> None:
    """Reflect the ball off a paddle; the hit offset controls the return angle."""
    state.speed = min(state.speed + BALL_RAMP, BALL_MAX_SPEED)
    offset = ((state.ball_y + BALL_SIZE / 2) - (paddle_y + PADDLE_H / 2)) / (PADDLE_H / 2)
    offset = max(-1.0, min(offset, 1.0))
    angle = offset * MAX_HIT_ANGLE
    state.ball_vx = state.speed * math.cos(angle) * direction
    state.ball_vy = state.speed * math.sin(angle)
    # Push the ball clear of the paddle so it cannot stick.
    if direction > 0.0:
        state.ball_x = paddle_edge_x + 1.0
    else:
        state.ball_x = paddle_edge_x - BALL_SIZE - 1.0


def after_point(state: GameState, beeper: Beeper, to_score: int, serve_dir: float) -> None:
    beeper.beep(BEEP_SCORE_HZ, seconds=0.16)
    if state.score_left >= to_score or state.score_right >= to_score:
        state.game_over = True
        state.winner = 1 if state.score_left >= to_score else 2
        return
    # Serve toward the player who conceded, so they get the first touch.
    start_serve(state, serve_dir=serve_dir)


def step_physics(state: GameState, dt: float, beeper: Beeper, to_score: int) -> None:
    """Advance the match by dt seconds (called with fixed PHYSICS_STEP substeps)."""
    if state.paused or state.game_over:
        return

    if state.serving:
        state.serve_timer -= dt
        if state.serve_timer <= 0.0:
            launch_ball_toward(state, state.serve_dir)
        return

    state.ball_x += state.ball_vx * dt
    state.ball_y += state.ball_vy * dt

    # Top and bottom walls.
    if state.ball_y <= 0.0:
        state.ball_y = 0.0
        state.ball_vy = abs(state.ball_vy)
        beeper.beep(BEEP_WALL_HZ)
    elif state.ball_y >= FIELD_H - BALL_SIZE:
        state.ball_y = FIELD_H - BALL_SIZE
        state.ball_vy = -abs(state.ball_vy)
        beeper.beep(BEEP_WALL_HZ)

    ball_top = state.ball_y
    ball_bottom = state.ball_y + BALL_SIZE

    # Left paddle.
    left_x = PADDLE_MARGIN
    if (
        state.ball_vx < 0.0
        and state.ball_x <= left_x + PADDLE_W
        and ball_bottom >= state.left_y
        and ball_top <= state.left_y + PADDLE_H
    ):
        hit_paddle(state, left_x + PADDLE_W, state.left_y, direction=1.0)
        beeper.beep(BEEP_PADDLE_HZ)

    # Right paddle.
    right_x = FIELD_W - PADDLE_MARGIN - PADDLE_W
    if (
        state.ball_vx > 0.0
        and state.ball_x + BALL_SIZE >= right_x
        and ball_bottom >= state.right_y
        and ball_top <= state.right_y + PADDLE_H
    ):
        hit_paddle(state, right_x, state.right_y, direction=-1.0)
        beeper.beep(BEEP_PADDLE_HZ)

    # Scoring.
    if state.ball_x + BALL_SIZE < 0.0:
        state.score_right += 1
        after_point(state, beeper, to_score, serve_dir=1.0)
    elif state.ball_x > FIELD_W:
        state.score_left += 1
        after_point(state, beeper, to_score, serve_dir=-1.0)


def move_paddles(state: GameState, held: frozenset[int], dt: float) -> None:
    left_up = sdl3.SDLK_W in held
    left_down = sdl3.SDLK_S in held
    if left_up != left_down:
        state.left_y += -PADDLE_SPEED * dt if left_up else PADDLE_SPEED * dt
        state.left_y = max(0.0, min(state.left_y, FIELD_H - PADDLE_H))

    # Simple AI: chase the ball with a capped speed and a small dead zone.
    target = state.ball_y + BALL_SIZE / 2 - PADDLE_H / 2
    if abs(target - state.right_y) > AI_DEADZONE:
        step = AI_MAX_SPEED * dt
        state.right_y += max(-step, min(step, target - state.right_y))
    state.right_y = max(0.0, min(state.right_y, FIELD_H - PADDLE_H))


def handle_events(state: GameState) -> bool:
    """Process events; returns False when the game should exit."""
    running = True
    for event in sdl3.poll_events():
        if event.type == sdl3.EVENT_QUIT:
            running = False
        elif event.type == sdl3.EVENT_KEY_DOWN:
            if event.key == sdl3.SDLK_ESCAPE:
                running = False
            elif event.key == sdl3.SDLK_SPACE:
                if state.game_over:
                    reset_match(state)
                elif state.serving:
                    launch_ball_toward(state, state.serve_dir)
                else:
                    state.paused = not state.paused
            elif event.key == sdl3.SDLK_R:
                reset_match(state)
    return running


def draw_score(renderer: sdl3.Renderer, state: GameState, sx: float, sy: float) -> None:
    size, gap = 12.0, 4.0

    def block(px: float, py: float, w: float, h: float) -> None:
        renderer.fill_rect(px * sx, py * sy, w * sx, h * sy)

    for score, offset in ((state.score_left, -1.0), (state.score_right, 1.0)):
        text = str(score)
        width = len(text) * (size + gap) - gap
        x = FIELD_W / 2 + offset * 70.0 - (width if offset > 0 else 0.0)
        for index, digit in enumerate(text):
            for row_index, row in enumerate(DIGITS[digit]):
                for col_index, cell in enumerate(row):
                    if cell == "1":
                        block(
                            x + index * (size + gap) + col_index * size,
                            36.0 + row_index * size,
                            size,
                            size,
                        )


def draw_banner_bar(renderer: sdl3.Renderer, sx: float, sy: float) -> None:
    bar_h = 64.0
    renderer.draw_color = COLOR_DIM
    renderer.fill_rect(0.0, (FIELD_H / 2 - bar_h / 2) * sy, FIELD_W * sx, bar_h * sy)
    renderer.draw_color = COLOR_FG


def render(renderer: sdl3.Renderer, state: GameState, sx: float, sy: float) -> None:
    renderer.draw_color = COLOR_BG
    renderer.clear()

    # Dashed center line.
    renderer.draw_color = COLOR_DIM
    dash, gap = 18.0, 14.0
    y = 0.0
    while y < FIELD_H:
        renderer.fill_rect((FIELD_W / 2 - 2.5) * sx, y * sy, 5.0 * sx, min(dash, FIELD_H - y) * sy)
        y += dash + gap

    renderer.draw_color = COLOR_FG
    renderer.fill_rect(PADDLE_MARGIN * sx, state.left_y * sy, PADDLE_W * sx, PADDLE_H * sy)
    renderer.fill_rect(
        (FIELD_W - PADDLE_MARGIN - PADDLE_W) * sx,
        state.right_y * sy,
        PADDLE_W * sx,
        PADDLE_H * sy,
    )
    if not state.serving and not state.paused:
        renderer.fill_rect(state.ball_x * sx, state.ball_y * sy, BALL_SIZE * sx, BALL_SIZE * sy)

    draw_score(renderer, state, sx, sy)

    if state.game_over or state.paused:
        draw_banner_bar(renderer, sx, sy)
    renderer.present()


def title_for(state: GameState) -> str:
    if state.game_over:
        return f"py-sdl3 Pong - PLAYER {state.winner} WINS (SPACE to restart)"
    if state.paused:
        return "py-sdl3 Pong - PAUSED (SPACE to resume)"
    return "py-sdl3 Pong"


def main() -> None:
    sdl3.init(sdl3.INIT_VIDEO | sdl3.INIT_EVENTS)
    try:
        sdl3.init_subsystem(sdl3.INIT_AUDIO)
    except sdl3.SdlError as exc:
        print(f"audio unavailable, continuing silently: {exc}")
    beeper = Beeper(enabled=True)
    try:
        with sdl3.Window("py-sdl3 Pong", 800, 600, sdl3.WINDOW_RESIZABLE) as window:
            with sdl3.Renderer(window) as renderer:
                state = GameState()
                reset_match(state)
                last_title = ""
                running = True
                previous = time.perf_counter()
                accumulator = 0.0

                while running:
                    running = handle_events(state)
                    if not running:
                        break

                    now = time.perf_counter()
                    dt = min(now - previous, 0.05)
                    previous = now
                    held = frozenset(sdl3.get_keyboard_state())
                    move_paddles(state, held, dt)
                    accumulator += dt
                    while accumulator >= PHYSICS_STEP:
                        step_physics(state, PHYSICS_STEP, beeper, TARGET_SCORE)
                        accumulator -= PHYSICS_STEP

                    width, height = window.size
                    render(renderer, state, width / FIELD_W, height / FIELD_H)

                    title = title_for(state)
                    if title != last_title:
                        window.title = title
                        last_title = title

                    time.sleep(0.004)
    finally:
        beeper.close()
        sdl3.quit()


if __name__ == "__main__":
    main()
