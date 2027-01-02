from __future__ import annotations

import os
import sys
from datetime import datetime, timezone

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3 import system, timer, ui


def test_timer_monotonicity_and_delay() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        t0 = timer.ticks()
        t0_ns = timer.ticks_ns()
        c0 = timer.perf_counter()
        freq = timer.perf_frequency()
        assert isinstance(t0, int)
        assert isinstance(t0_ns, int)
        assert isinstance(c0, int)
        assert freq > 0

        timer.delay(2)
        timer.delay_ns(500_000)
        timer.delay_precise(500_000)

        t1 = timer.ticks()
        t1_ns = timer.ticks_ns()
        c1 = timer.perf_counter()
        assert t1 >= t0
        assert t1_ns > t0_ns
        assert c1 > c0

        now_ns = timer.now_ns()
        assert isinstance(now_ns, int)
        assert now_ns > 0
        dt = timer.to_datetime(now_ns)
        assert isinstance(dt, datetime)
        assert dt.tzinfo is timezone.utc
    finally:
        sdl3.quit()


def test_hints_set_get_reset() -> None:
    key = "PYSDL3_WAVE2_TEST_HINT"
    try:
        system.reset_hint(key)
        assert system.get_hint(key) is None
        assert system.set_hint(key, "alpha", system.HintPriority.NORMAL)
        assert system.get_hint(key) == "alpha"
        # Default priority should not override NORMAL.
        assert not system.set_hint(key, "beta", system.HintPriority.DEFAULT)
        assert system.get_hint(key) == "alpha"
        # OVERRIDE priority should replace NORMAL.
        assert system.set_hint(key, "gamma", system.HintPriority.OVERRIDE)
        assert system.get_hint(key) == "gamma"
        assert system.reset_hint(key)
        assert system.get_hint(key) is None
    finally:
        system.reset_hint(key)


def test_log_priorities_and_message() -> None:
    try:
        system.set_log_priority(system.LogCategory.APPLICATION, system.LogPriority.WARN)
        assert system.get_log_priority(system.LogCategory.APPLICATION) == system.LogPriority.WARN
        system.set_log_priority(system.LogCategory.CUSTOM, system.LogPriority.DEBUG)
        assert system.get_log_priority(system.LogCategory.CUSTOM) == system.LogPriority.DEBUG
        system.log("wave2 test message", system.LogCategory.APPLICATION, system.LogPriority.INFO)
        system.reset_log_priorities()
    finally:
        system.reset_log_priorities()


def test_power_locales_cpu_info() -> None:
    p = system.power_info()
    assert isinstance(p, system.PowerInfo)
    assert isinstance(p.state, system.PowerState)
    assert isinstance(p.seconds_left, int)
    assert isinstance(p.percent, int)

    locs = system.locales()
    assert isinstance(locs, list)
    for loc in locs:
        assert isinstance(loc, system.Locale)
        assert isinstance(loc.language, str)
        assert loc.country is None or isinstance(loc.country, str)

    cpu = system.cpu_info()
    assert isinstance(cpu, system.CpuInfo)
    assert cpu.logical_cores >= 1
    assert cpu.cache_line_size >= 0
    assert cpu.system_ram_mb >= 0
    assert isinstance(cpu.has_sse, bool)
    assert isinstance(cpu.has_sse2, bool)
    assert isinstance(cpu.has_avx, bool)
    assert isinstance(cpu.has_avx2, bool)
    assert isinstance(cpu.has_neon, bool)


def test_clipboard_graceful_in_dummy_driver() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        assert isinstance(system.clipboard_has_text(), bool)
        try:
            system.clipboard_set_text("py-sdl3-wave2")
            text = system.clipboard_get_text()
            assert isinstance(text, str)
            if system.clipboard_has_text():
                assert text == "py-sdl3-wave2"
            system.clipboard_clear()
        except sdl3.SdlError:
            # Some headless video drivers do not implement clipboard storage.
            pass
    finally:
        sdl3.quit()


def test_ui_enums_and_tray_supported() -> None:
    assert ui.MessageBoxFlag.ERROR == 0x10
    assert ui.MessageBoxFlag.WARNING == 0x20
    assert ui.MessageBoxFlag.INFORMATION == 0x40
    assert ui.MessageBoxFlag.BUTTONS_LEFT_TO_RIGHT == 0x80
    assert ui.MessageBoxFlag.BUTTONS_RIGHT_TO_LEFT == 0x100
    assert isinstance(ui.tray_supported(), bool)


@pytest.mark.skipif(sys.platform != "emscripten", reason="Emscripten only")
def test_message_box_is_rejected_on_emscripten() -> None:
    with pytest.raises(NotImplementedError, match="Emscripten"):
        ui.message_box(ui.MessageBoxFlag.ERROR, "title", "message")
