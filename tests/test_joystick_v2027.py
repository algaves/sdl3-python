"""Tests for the v2027a0 joystick/gamepad additions.

Mapping functions run without hardware; device tests skip when nothing is attached.
"""

from __future__ import annotations

import contextlib
import os
from typing import TYPE_CHECKING, Any

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3.guid import GUID
from sdl3.system import PowerInfo, PowerState

if TYPE_CHECKING:
    from collections.abc import Callable, Iterator
    from pathlib import Path

    Member = Callable[[Any], object]

FLAGS = sdl3.INIT_JOYSTICK | sdl3.INIT_GAMEPAD

COMMON_MEMBERS: list[Member] = [
    lambda d: d.guid,
    lambda d: d.vendor,
    lambda d: d.product,
    lambda d: d.power_info,
    lambda d: d.connection_state,
    lambda d: d.rumble(1, 1, 1),
    lambda d: d.rumble_triggers(1, 1, 1),
    lambda d: d.set_led(1, 2, 3),
]
JOYSTICK_MEMBERS: list[Member] = [
    *COMMON_MEMBERS,
    lambda d: d.num_hats,
    lambda d: d.num_balls,
    lambda d: d.get_hat(0),
    lambda d: d.get_ball(0),
]
GAMEPAD_MEMBERS: list[Member] = [*COMMON_MEMBERS, lambda d: d.mapping]


def assert_dead(device: object, members: list[Member]) -> None:
    for member in members:
        with pytest.raises(ValueError, match="closed"):
            member(device)


@pytest.fixture(autouse=True)
def sdl() -> Iterator[None]:
    sdl3.init(FLAGS)
    yield
    sdl3.quit()


def mapping_line(guid: str, name: str, button: int = 0) -> str:
    return f"{guid},{name},a:b{button},platform:{sdl3.get_platform()},"


def test_constants() -> None:
    assert sdl3.HAT_CENTERED == 0
    assert sdl3.HAT_RIGHTUP == sdl3.HAT_RIGHT | sdl3.HAT_UP
    assert sdl3.HAT_LEFTDOWN == sdl3.HAT_LEFT | sdl3.HAT_DOWN
    states = {
        sdl3.JOYSTICK_CONNECTION_UNKNOWN,
        sdl3.JOYSTICK_CONNECTION_WIRED,
        sdl3.JOYSTICK_CONNECTION_WIRELESS,
    }
    assert len(states) == 3


def test_add_and_get_gamepad_mapping() -> None:
    guid = "03000000aaaa0000bbbb000001000000"
    assert sdl3.add_gamepad_mapping(mapping_line(guid, "First")) is True
    assert sdl3.add_gamepad_mapping(mapping_line(guid, "Second", 1)) is False
    mapping = sdl3.get_gamepad_mapping(GUID.from_string(guid))
    assert mapping is not None
    assert mapping.startswith(f"{guid},Second,")
    assert "a:b1" in mapping


def test_gamepad_mapping_errors() -> None:
    unknown = GUID.from_string("03000000dead0000beef000001000000")
    assert sdl3.get_gamepad_mapping(unknown) is None
    with pytest.raises(sdl3.SdlError):
        sdl3.add_gamepad_mapping("not a mapping")
    with pytest.raises(TypeError):
        sdl3.add_gamepad_mapping(b"bytes")  # type: ignore[arg-type]
    with pytest.raises(TypeError):
        sdl3.get_gamepad_mapping(bytes(16))  # type: ignore[arg-type]


def test_add_gamepad_mappings_from_file(tmp_path: Path) -> None:
    guid = "03000000cccc0000dddd000001000000"
    skipped = "03000000eeee0000ffff000001000000"
    database = tmp_path / "gamecontrollerdb.txt"
    database.write_text(
        f"# comment\n{mapping_line(guid, 'FromFile')}\n{skipped},Other,a:b0,platform:Nowhere,\n"
    )
    assert sdl3.add_gamepad_mappings_from_file(database) == 1
    assert sdl3.get_gamepad_mapping(GUID.from_string(guid)) is not None
    assert sdl3.get_gamepad_mapping(GUID.from_string(skipped)) is None
    with pytest.raises(sdl3.SdlError):
        sdl3.add_gamepad_mappings_from_file(tmp_path / "missing.txt")


@pytest.mark.parametrize(
    ("cls", "members"), [(sdl3.Joystick, JOYSTICK_MEMBERS), (sdl3.Gamepad, GAMEPAD_MEMBERS)]
)
def test_unopened_device_rejects_new_members(cls: type, members: list[Member]) -> None:
    assert_dead(cls.__new__(cls), members)


def open_joystick() -> sdl3.Joystick:
    ids = sdl3.get_joysticks()
    if not ids:
        pytest.skip("no joystick attached")
    return sdl3.Joystick(ids[0])


def open_gamepad() -> sdl3.Gamepad:
    ids = sdl3.get_gamepads()
    if not ids:
        pytest.skip("no gamepad attached")
    return sdl3.Gamepad(ids[0])


def check_common(device: sdl3.Joystick | sdl3.Gamepad) -> None:
    assert isinstance(device.guid, GUID)
    assert 0 <= device.vendor <= 0xFFFF
    assert 0 <= device.product <= 0xFFFF
    power = device.power_info
    assert isinstance(power, PowerInfo)
    assert isinstance(power.state, PowerState)
    assert -1 <= power.percent <= 100
    assert device.connection_state in (
        sdl3.JOYSTICK_CONNECTION_UNKNOWN,
        sdl3.JOYSTICK_CONNECTION_WIRED,
        sdl3.JOYSTICK_CONNECTION_WIRELESS,
    )
    for bad in (-1, 0x10000):
        with pytest.raises(ValueError, match="intensity"):
            device.rumble(bad, 0, 0)
        with pytest.raises(ValueError, match="intensity"):
            device.rumble_triggers(0, bad, 0)
    for bad in (-1, 2**32):
        with pytest.raises(ValueError, match="duration_ms"):
            device.rumble(0, 0, bad)
    for bad in (-1, 256):
        with pytest.raises(ValueError, match="LED"):
            device.set_led(0, bad, 0)
    # Support depends on the hardware: success or SdlError are both valid.
    for action in COMMON_MEMBERS[-3:]:
        with contextlib.suppress(sdl3.SdlError):
            action(device)


def test_joystick_device() -> None:
    with open_joystick() as joystick:
        check_common(joystick)
        for hat in range(joystick.num_hats):
            assert 0 <= joystick.get_hat(hat) <= 0x0F
        for ball in range(joystick.num_balls):
            assert len(joystick.get_ball(ball)) == 2
        for bad in (-1, joystick.num_hats):
            with pytest.raises(ValueError, match="hat out of range"):
                joystick.get_hat(bad)
        for bad in (-1, joystick.num_balls):
            with pytest.raises(ValueError, match="ball out of range"):
                joystick.get_ball(bad)
    assert_dead(joystick, JOYSTICK_MEMBERS)


def test_gamepad_device() -> None:
    with open_gamepad() as gamepad:
        check_common(gamepad)
        assert gamepad.mapping.startswith(str(gamepad.guid)[:4])
        assert sdl3.get_gamepad_mapping(gamepad.guid) is not None
    assert_dead(gamepad, GAMEPAD_MEMBERS)


def test_devices_are_dead_after_quit() -> None:
    joystick = open_joystick()
    sdl3.quit()
    assert_dead(joystick, JOYSTICK_MEMBERS)


def test_gamepad_after_quit_subsystem() -> None:
    gamepad = open_gamepad()
    sdl3.quit_subsystem(sdl3.INIT_GAMEPAD)
    assert_dead(gamepad, COMMON_MEMBERS)


def test_gamepad_is_dead_after_quit() -> None:
    gamepad = open_gamepad()
    sdl3.quit()
    assert_dead(gamepad, GAMEPAD_MEMBERS)
