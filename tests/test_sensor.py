from __future__ import annotations

import os

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import sensor


def test_sensor_constants_and_enum() -> None:
    assert sensor.SensorType.INVALID == -1
    assert sensor.SensorType.UNKNOWN == 0
    assert sensor.SensorType.ACCEL == 1
    assert sensor.SensorType.GYRO == 2
    assert pytest.approx(9.80665, rel=1e-4) == sensor.STANDARD_GRAVITY
    assert isinstance(sdl3.EVENT_SENSOR_UPDATE, int)


def test_sensor_enumerate_and_invalid_id() -> None:
    sdl3.init(sdl3.INIT_SENSOR)
    try:
        ids = sensor.get_ids()
        assert isinstance(ids, list)
        assert all(isinstance(i, int) for i in ids)
        infos = sensor.list_sensors()
        assert len(infos) == len(ids)
        sensor.update()
        with pytest.raises(sdl3.SdlError):
            sensor.Sensor(999999)
    finally:
        sdl3.quit()


def test_sensor_open_if_available() -> None:
    sdl3.init(sdl3.INIT_SENSOR)
    try:
        ids = sensor.get_ids()
        if not ids:
            pytest.skip("no hardware sensors available")
        with sensor.Sensor(ids[0]) as dev:
            assert isinstance(dev.id, int)
            assert isinstance(dev.name, str)
            assert isinstance(dev.type, sensor.SensorType)
            assert not dev.is_closed
            sensor.update()
            data = dev.data
            assert isinstance(data, tuple)
            assert len(data) == 3
            assert len(dev.read(3)) == 3
            assert "Sensor" in repr(dev)
        assert dev.is_closed
        dev.close()  # idempotent
    finally:
        sdl3.quit()
