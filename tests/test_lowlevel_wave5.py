from __future__ import annotations

import os
import sys

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import guid, hidapi, loadso, thread


def test_guid_roundtrip_equality_hash() -> None:
    raw = bytes(range(16))
    g1 = guid.GUID.from_bytes(raw)
    assert g1.to_bytes() == raw
    hex_str = str(g1)
    assert isinstance(hex_str, str)
    assert len(hex_str) == 32

    g2 = guid.GUID.from_string(hex_str)
    assert g1 == g2
    assert hash(g1) == hash(g2)
    assert repr(g1) == f"GUID({hex_str!r})"
    assert g1 != "not a guid"

    g3 = guid.GUID.from_bytes(bytes(16))
    assert g1 != g3

    with pytest.raises(ValueError, match="16 bytes"):
        guid.GUID.from_bytes(b"\x00" * 15)
    with pytest.raises(ValueError, match="16 bytes"):
        guid.GUID(b"\x00" * 17)


@pytest.mark.skipif(sys.platform == "emscripten", reason="HIDAPI is not supported on Emscripten")
def test_hidapi_init_enumerate_exit() -> None:
    hidapi.init()
    try:
        devs = hidapi.enumerate()
        assert isinstance(devs, list)
        for info in devs:
            assert isinstance(info, hidapi.HidDeviceInfo)
            assert isinstance(info.path, str)
            assert isinstance(info.vendor_id, int)
            assert isinstance(info.product_id, int)
    finally:
        hidapi.exit()


@pytest.mark.skipif(
    sys.platform == "emscripten", reason="dynamic loading is not supported on Emscripten"
)
def test_loadso_invalid_path() -> None:
    with pytest.raises(sdl3.SdlError):
        loadso.SharedObject("/nonexistent/path/to/libpysdl3_does_not_exist.so")


def test_thread_id_and_priority() -> None:
    tid = thread.current_thread_id()
    assert isinstance(tid, int)
    assert tid != 0 or sys.platform == "emscripten"  # no threads, no ids

    assert thread.ThreadPriority.LOW == 0
    assert thread.ThreadPriority.NORMAL == 1
    assert thread.ThreadPriority.HIGH == 2
    assert thread.ThreadPriority.TIME_CRITICAL == 3

    res = thread.set_current_thread_priority(thread.ThreadPriority.NORMAL)
    assert isinstance(res, bool)


def test_mutex_lock_try_lock_unlock_context_manager() -> None:
    mtx = thread.Mutex()
    mtx.lock()
    try:
        assert mtx.try_lock() is True
        mtx.unlock()
    finally:
        mtx.unlock()

    with mtx as entered:
        assert entered is mtx


def test_atomic_int_operations() -> None:
    a = thread.AtomicInt(10)
    assert a.get() == 10
    assert repr(a) == "AtomicInt(10)"

    old = a.set(20)
    assert old == 10
    assert a.get() == 20

    prev = a.add(5)
    assert prev == 20
    assert a.get() == 25

    assert a.compare_and_swap(99, 100) is False
    assert a.get() == 25

    assert a.compare_and_swap(25, 42) is True
    assert a.get() == 42
