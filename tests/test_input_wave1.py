from __future__ import annotations

import os

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import haptic, mouse, touch


def test_mouse_constants_and_enums() -> None:
    assert mouse.MouseButton.LEFT == 1
    assert mouse.MouseButton.MIDDLE == 2
    assert mouse.MouseButton.RIGHT == 3
    assert mouse.MouseButton.X1 == 4
    assert mouse.MouseButton.X2 == 5
    assert mouse.SystemCursor.DEFAULT == 0
    assert mouse.SystemCursor.POINTER == 11

    st = mouse.MouseState(buttons=1, x=10.0, y=20.0)
    assert st.is_pressed(mouse.MouseButton.LEFT)
    assert not st.is_pressed(mouse.MouseButton.RIGHT)


def test_mouse_state_visibility_and_cursor() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        st = mouse.state()
        gst = mouse.global_state()
        rst = mouse.relative_state()
        assert isinstance(st, mouse.MouseState)
        assert isinstance(gst, mouse.MouseState)
        assert isinstance(rst, mouse.MouseState)
        assert isinstance(mouse.is_visible(), bool)

        mouse.hide()
        mouse.show()

        with sdl3.Window("mouse-test", 64, 64) as win:
            mouse.warp(win, 10.0, 20.0)

        try:
            with mouse.Cursor.from_system(mouse.SystemCursor.DEFAULT) as cur:
                assert not cur.is_closed
                assert "Cursor" in repr(cur)
                cur.set()
            assert cur.is_closed
            cur.close()  # idempotent
        except sdl3.SdlError as exc:
            if "not currently supported" in str(exc):
                pytest.skip(f"system cursors unavailable under headless driver: {exc}")
            raise
    finally:
        sdl3.quit()


def test_touch_constants_and_enumerate() -> None:
    assert touch.TouchDeviceType.INVALID == -1
    assert touch.TouchDeviceType.DIRECT == 0
    assert touch.TouchDeviceType.INDIRECT_ABSOLUTE == 1
    assert touch.TouchDeviceType.INDIRECT_RELATIVE == 2
    assert touch.PenInputFlags.DOWN == 1
    assert touch.PenInputFlags.ERASER_TIP == (1 << 30)
    assert touch.PenAxis.PRESSURE == 0
    assert touch.PenAxis.TANGENTIAL_PRESSURE == 6

    sdl3.init(sdl3.INIT_VIDEO)
    try:
        devs = touch.devices()
        assert isinstance(devs, list)
        if not devs:
            pytest.skip("no touch devices available")
        assert isinstance(devs[0], touch.TouchDevice)
        fings = touch.fingers(devs[0].id)
        assert isinstance(fings, list)
    finally:
        sdl3.quit()


def test_haptic_enumerate_and_invalid_id() -> None:
    sdl3.init(sdl3.INIT_HAPTIC)
    try:
        ids = haptic.get_ids()
        assert isinstance(ids, list)
        assert all(isinstance(i, int) for i in ids)
        with pytest.raises(sdl3.SdlError):
            haptic.Haptic(999999)
    finally:
        sdl3.quit()


def test_haptic_open_if_available() -> None:
    sdl3.init(sdl3.INIT_HAPTIC)
    try:
        ids = haptic.get_ids()
        if not ids:
            pytest.skip("no haptic devices available")
        with haptic.Haptic(ids[0]) as dev:
            assert isinstance(dev.id, int)
            assert isinstance(dev.name, str)
            assert not dev.is_closed
            assert "Haptic" in repr(dev)
        assert dev.is_closed
        dev.close()  # idempotent
    finally:
        sdl3.quit()
