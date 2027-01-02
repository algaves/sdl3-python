from __future__ import annotations

import os

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3
from sdl3 import system

ANDROID_FUNCS = [
    "get_android_sdk_version",
    "get_android_internal_storage_path",
    "get_android_external_storage_path",
    "get_android_external_storage_state",
    "get_android_cache_path",
    "send_android_back_button",
    "get_android_jni_env",
    "get_android_activity",
]

ON_ANDROID = sdl3.get_platform() == "Android"


def test_get_revision_returns_string() -> None:
    revision = sdl3.get_revision()
    assert isinstance(revision, str)
    assert revision != ""


def test_get_revision_is_stable_and_needs_no_init() -> None:
    assert sdl3.get_revision() == sdl3.get_revision()


@pytest.mark.skipif(ON_ANDROID, reason="non-Android error path")
@pytest.mark.parametrize("name", ANDROID_FUNCS)
def test_android_helpers_raise_off_android(name: str) -> None:
    with pytest.raises(NotImplementedError):
        getattr(system, name)()


@pytest.mark.skipif(ON_ANDROID, reason="non-Android error path")
def test_android_helpers_raise_even_after_init_and_quit() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        with pytest.raises(NotImplementedError):
            system.get_android_sdk_version()
    finally:
        sdl3.quit()
    with pytest.raises(NotImplementedError):
        system.get_android_cache_path()


@pytest.mark.skipif(not ON_ANDROID, reason="requires an Android device")
def test_android_sdk_version_and_paths() -> None:
    assert system.get_android_sdk_version() >= 10
    assert isinstance(system.get_android_internal_storage_path(), str)
    assert isinstance(system.get_android_cache_path(), str)
    state = system.get_android_external_storage_state()
    assert isinstance(state, int)
    assert state & ~0b11 == 0
    env = system.get_android_jni_env()
    assert isinstance(env, int)
    assert env != 0
