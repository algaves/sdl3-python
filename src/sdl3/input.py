"""Frame-based keyboard and mouse state on top of SDL3 events.

Feed every event of a frame to :meth:`Input.handle_event`, call
:meth:`Input.update` once, then query::

    state = Input()
    while running:
        for event in sdl3.poll_events():
            state.handle_event(event)
        state.update()
        if state.key_pressed("escape"):
            running = False

Keys are physical keys: an ``int`` is always a ``SCANCODE_*`` value (not a
``K_*`` key code), and a ``str`` is a key name such as ``"a"``, ``"space"``,
``"left"``, ``"esc"`` or ``"left shift"``, compared case-insensitively.
"""

from __future__ import annotations

import sdl3

from .mouse import MouseButton
from .mouse import state as _mouse_state

_SCANCODE_COUNT = 512
_MAX_BUTTON = 32


def _normalize(name: str) -> str:
    name = name.casefold()
    return name.replace(" ", "").replace("_", "") if len(name) > 1 else name


_key_table: dict[str, int] = {}


def _key_names() -> dict[str, int]:
    if not _key_table:
        table = {
            _normalize(name[len("SCANCODE_") :]): int(getattr(sdl3, name))
            for name in dir(sdl3)
            if name.startswith("SCANCODE_") and name != "SCANCODE_UNKNOWN"
        }
        # SDL's own spellings, e.g. "Left Shift" or "Keypad 1".
        for scancode in list(table.values()):
            spelled = sdl3.get_scancode_name(scancode)
            if spelled:
                table.setdefault(_normalize(spelled), scancode)
        table.setdefault("esc", sdl3.SCANCODE_ESCAPE)
        table.setdefault("enter", sdl3.SCANCODE_RETURN)
        _key_table.update(table)
    return _key_table


def _scancode(key: int | str) -> int:
    if isinstance(key, str):
        try:
            return _key_names()[_normalize(key)]
        except KeyError:
            raise ValueError(f"unknown key name: {key!r}") from None
    if not 0 <= key < _SCANCODE_COUNT:
        raise ValueError(f"scancode out of range: {key}")
    return int(key)


def _button(button: MouseButton | int | str) -> int:
    if isinstance(button, str):
        try:
            return int(MouseButton[button.upper()])
        except KeyError:
            raise ValueError(f"unknown mouse button name: {button!r}") from None
    if not 1 <= button <= _MAX_BUTTON:
        raise ValueError(f"mouse button out of range: {button}")
    return int(button)


class Input:
    """Keyboard and mouse state with per-frame pressed and released edges.

    Queries return what the last :meth:`update` published, not what has been
    handled since. A key that goes down and up within one frame is reported as
    both pressed and released, and not held. Key repeat does not report a new
    press. Keys and buttons already down when the object is created are not
    known to it; such a key shows as held, not pressed, from its first repeat.

    Losing window focus releases everything still held at the next
    :meth:`update`, unless another window of the application gained focus.

    The mouse position is in whole pixels, taken from button and motion events.
    The delta is the sum of ``xrel`` and ``yrel`` of the motion events, so it
    also works in relative mouse mode. The wheel is the sum of the raw event
    values; ``MOUSEWHEEL_FLIPPED`` is not undone.
    """

    def __init__(self) -> None:
        # Live state, changed by handle_event().
        self._down: set[int] = set()
        self._buttons: set[int] = set()
        self._new_pressed: set[int] = set()
        self._new_released: set[int] = set()
        self._new_clicked: set[int] = set()
        self._new_unclicked: set[int] = set()
        self._new_delta = (0.0, 0.0)
        self._new_wheel = (0.0, 0.0)
        self._new_mods = sdl3.get_mod_state()
        start = _mouse_state()
        self._new_pos = (start.x, start.y)
        self._focus_lost = False
        # Published state, changed by update().
        self._held: frozenset[int] = frozenset()
        self._pressed: frozenset[int] = frozenset()
        self._released: frozenset[int] = frozenset()
        self._mouse_held: frozenset[int] = frozenset()
        self._mouse_pressed: frozenset[int] = frozenset()
        self._mouse_released: frozenset[int] = frozenset()
        self._mods = self._new_mods
        self._pos = self._new_pos
        self._delta = (0.0, 0.0)
        self._wheel = (0.0, 0.0)

    def handle_event(self, event: sdl3.Event) -> None:
        """Record one event. Events unrelated to keyboard and mouse are ignored."""
        kind = event.type
        if kind in (sdl3.EVENT_KEY_DOWN, sdl3.EVENT_KEY_UP):
            self._new_mods = event.mod
            scancode = event.scancode
            if kind == sdl3.EVENT_KEY_UP:
                if scancode in self._down:
                    self._down.remove(scancode)
                    self._new_released.add(scancode)
            elif scancode not in self._down:
                self._down.add(scancode)
                if not event.repeat:
                    self._new_pressed.add(scancode)
        elif kind == sdl3.EVENT_MOUSE_MOTION:
            dx, dy = self._new_delta
            self._new_delta = (dx + event.xrel, dy + event.yrel)
            self._new_pos = (float(event.x), float(event.y))
        elif kind in (sdl3.EVENT_MOUSE_BUTTON_DOWN, sdl3.EVENT_MOUSE_BUTTON_UP):
            button = event.button
            self._new_pos = (float(event.x), float(event.y))
            if kind == sdl3.EVENT_MOUSE_BUTTON_UP:
                if button in self._buttons:
                    self._buttons.remove(button)
                    self._new_unclicked.add(button)
            elif button not in self._buttons:
                self._buttons.add(button)
                self._new_clicked.add(button)
        elif kind == sdl3.EVENT_MOUSE_WHEEL:
            wx, wy = self._new_wheel
            self._new_wheel = (wx + event.wheel_x, wy + event.wheel_y)
        elif kind == sdl3.EVENT_WINDOW_FOCUS_LOST:
            self._focus_lost = True
        elif kind == sdl3.EVENT_WINDOW_FOCUS_GAINED:
            self._focus_lost = False

    def update(self) -> None:
        """Publish the events handled since the previous call as one frame."""
        if self._focus_lost:
            self._new_released |= self._down
            self._new_unclicked |= self._buttons
            self._down.clear()
            self._buttons.clear()
            self._new_mods = sdl3.KMOD_NONE
            self._focus_lost = False
        self._held = frozenset(self._down)
        self._pressed = frozenset(self._new_pressed)
        self._released = frozenset(self._new_released)
        self._mouse_held = frozenset(self._buttons)
        self._mouse_pressed = frozenset(self._new_clicked)
        self._mouse_released = frozenset(self._new_unclicked)
        self._mods = self._new_mods
        self._pos = self._new_pos
        self._delta = self._new_delta
        self._wheel = self._new_wheel
        self._new_pressed.clear()
        self._new_released.clear()
        self._new_clicked.clear()
        self._new_unclicked.clear()
        self._new_delta = (0.0, 0.0)
        self._new_wheel = (0.0, 0.0)

    def key_pressed(self, key: int | str) -> bool:
        """Return True if the key went down during the last frame."""
        return _scancode(key) in self._pressed

    def key_held(self, key: int | str) -> bool:
        """Return True if the key was down at the end of the last frame."""
        return _scancode(key) in self._held

    def key_released(self, key: int | str) -> bool:
        """Return True if the key went up during the last frame."""
        return _scancode(key) in self._released

    def axis(self, negative: int | str, positive: int | str) -> float:
        """Return -1.0, 0.0 or 1.0 from two held keys."""
        return float(self.key_held(positive)) - float(self.key_held(negative))

    def mouse_pressed(self, button: MouseButton | int | str) -> bool:
        """Return True if the button went down during the last frame."""
        return _button(button) in self._mouse_pressed

    def mouse_held(self, button: MouseButton | int | str) -> bool:
        """Return True if the button was down at the end of the last frame."""
        return _button(button) in self._mouse_held

    def mouse_released(self, button: MouseButton | int | str) -> bool:
        """Return True if the button went up during the last frame."""
        return _button(button) in self._mouse_released

    @property
    def mods(self) -> int:
        """``KMOD_*`` mask as of the last keyboard event."""
        return self._mods

    @property
    def shift(self) -> bool:
        return bool(self._mods & sdl3.KMOD_SHIFT)

    @property
    def ctrl(self) -> bool:
        return bool(self._mods & sdl3.KMOD_CTRL)

    @property
    def alt(self) -> bool:
        return bool(self._mods & sdl3.KMOD_ALT)

    @property
    def gui(self) -> bool:
        return bool(self._mods & sdl3.KMOD_GUI)

    @property
    def mouse_pos(self) -> tuple[float, float]:
        """Mouse position relative to the window."""
        return self._pos

    @property
    def mouse_delta(self) -> tuple[float, float]:
        """Mouse movement during the last frame."""
        return self._delta

    @property
    def wheel(self) -> tuple[float, float]:
        """Scroll amount of the last frame: (right, away from the user)."""
        return self._wheel


class KeyboardState:
    """Snapshot of the held keys, as returned by :func:`keys`."""

    def __init__(self, keycodes: set[int]) -> None:
        self._keycodes = frozenset(keycodes)

    def __contains__(self, key: int | str) -> bool:
        # get_keyboard_state() reports key codes, made with this same call.
        code = sdl3.get_key_from_scancode(_scancode(key), sdl3.KMOD_NONE, True)
        return code in self._keycodes

    def __repr__(self) -> str:
        return f"<KeyboardState ({len(self._keycodes)} held)>"


class Mouse:
    """Snapshot of the mouse, as returned by :func:`mouse`."""

    def __init__(self, buttons: int, pos: tuple[float, float], delta: tuple[float, float]) -> None:
        self._buttons = buttons
        self.pos = pos
        self.delta = delta

    def _is_down(self, button: MouseButton) -> bool:
        return bool(self._buttons & (1 << (button - 1)))

    @property
    def left(self) -> bool:
        return self._is_down(MouseButton.LEFT)

    @property
    def middle(self) -> bool:
        return self._is_down(MouseButton.MIDDLE)

    @property
    def right(self) -> bool:
        return self._is_down(MouseButton.RIGHT)

    def __repr__(self) -> str:
        return f"<Mouse pos={self.pos} delta={self.delta}>"


_last_pos: tuple[float, float] | None = None


def keys() -> KeyboardState:
    """Return the keys held now. Call ``pump_events()`` (or poll) first."""
    return KeyboardState(sdl3.get_keyboard_state())


def mouse() -> Mouse:
    """Return the mouse state now. Call ``pump_events()`` (or poll) first.

    ``delta`` is the change of position since the previous call to this
    function, ``(0.0, 0.0)`` on the first one. SDL's relative motion counter
    (``sdl3.mouse.relative_state``) is left alone.
    """
    global _last_pos  # noqa: PLW0603
    now = _mouse_state()
    last = _last_pos or (now.x, now.y)
    _last_pos = (now.x, now.y)
    return Mouse(now.buttons, _last_pos, (now.x - last[0], now.y - last[1]))


__all__: list[str] = ["Input", "KeyboardState", "Mouse", "keys", "mouse"]
