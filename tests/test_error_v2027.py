"""SDL_error.h API: exceptions, thread-local helpers and error_scope()."""

from __future__ import annotations

import sys
import threading
from typing import TYPE_CHECKING

import pytest

import sdl3
from sdl3 import filesystem

if TYPE_CHECKING:
    from pathlib import Path


@pytest.fixture(autouse=True)
def _clean_error() -> None:
    sdl3.clear_error()


def test_hierarchy() -> None:
    assert issubclass(sdl3.SdlError, RuntimeError)
    assert issubclass(sdl3.SdlMemoryError, sdl3.SdlError)
    assert issubclass(sdl3.SdlMemoryError, MemoryError)
    assert sdl3.SdlMemoryError.__module__ == "sdl3"
    assert all(hasattr(sdl3, name) for name in ("set_error", "check_error", "error_scope"))


def test_set_get_clear() -> None:
    sdl3.set_error("boom")
    assert sdl3.get_error() == "boom"
    sdl3.clear_error()
    assert sdl3.get_error() == ""


def test_format_directives_are_literal() -> None:
    sdl3.set_error("%s %d %n %%")
    assert sdl3.get_error() == "%s %d %n %%"


def test_set_error_accepts_exceptions() -> None:
    sdl3.set_error(ValueError("bad value"))
    assert sdl3.get_error() == "bad value"


def test_set_error_rejects_bad_input() -> None:
    with pytest.raises(TypeError):
        sdl3.set_error(1)  # type: ignore[arg-type]
    with pytest.raises(ValueError, match="null"):
        sdl3.set_error("a\0b")
    sdl3.set_error("lone \udcff surrogate")
    assert sdl3.get_error() == "lone ? surrogate"


def test_check_error() -> None:
    sdl3.check_error()
    sdl3.set_error("broken")
    with pytest.raises(sdl3.SdlError, match="broken") as info:
        sdl3.check_error()
    assert type(info.value) is sdl3.SdlError
    assert sdl3.get_error() == ""


def test_long_multibyte_message() -> None:
    message = "é€" * 2000
    sdl3.set_error(message)
    with pytest.raises(sdl3.SdlError) as info:
        sdl3.check_error()
    expected = message
    if sys.platform == "emscripten":  # SDL keeps 127 bytes of message without threads
        expected = message.encode()[:127].decode(errors="replace")
    assert str(info.value) == expected


@pytest.mark.parametrize("caught", [MemoryError, sdl3.SdlError, RuntimeError])
def test_out_of_memory(caught: type[Exception]) -> None:
    sdl3.set_error("Out of memory")
    with pytest.raises(caught) as info:
        sdl3.check_error()
    assert type(info.value) is sdl3.SdlMemoryError


def test_from_sdl() -> None:
    sdl3.set_error("kept")
    assert str(sdl3.SdlError.from_sdl(clear=False)) == "kept"
    assert sdl3.get_error() == "kept"
    assert str(sdl3.SdlError.from_sdl("unused")) == "kept"
    assert sdl3.get_error() == ""
    assert str(sdl3.SdlError.from_sdl("fallback")) == "fallback"
    assert str(sdl3.SdlError.from_sdl(fallback="named")) == "named"
    assert str(sdl3.SdlError.from_sdl()) == ""


def test_from_sdl_class_selection() -> None:
    class LoadError(sdl3.SdlError):
        pass

    sdl3.set_error("Out of memory")
    assert type(sdl3.SdlError.from_sdl()) is sdl3.SdlMemoryError
    sdl3.set_error("Out of memory")
    assert type(LoadError.from_sdl()) is LoadError


def test_failed_call_ignores_stale_error() -> None:
    sdl3.set_error("stale message")
    with pytest.raises(sdl3.SdlError) as info:
        sdl3.IOStream.from_file("/nonexistent/sdl3-test", "rb")
    assert str(info.value)
    assert "stale message" not in str(info.value)


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no threads")
def test_errors_are_thread_local() -> None:
    sdl3.set_error("main")
    seen: list[str] = []

    def worker() -> None:
        seen.append(sdl3.get_error())
        sdl3.set_error("worker")

    thread = threading.Thread(target=worker)
    thread.start()
    thread.join()
    assert seen == [""]
    assert sdl3.get_error() == "main"


@pytest.mark.parametrize("bridge", [False, True])
def test_error_scope_clears_on_entry_and_exit(bridge: bool) -> None:
    sdl3.set_error("stale")
    with sdl3.error_scope(bridge=bridge):
        assert sdl3.get_error() == ""
        sdl3.set_error("inside")
    assert sdl3.get_error() == ""


def test_error_scope_without_bridge() -> None:
    with pytest.raises(KeyError), sdl3.error_scope():  # noqa: PT012
        sdl3.set_error("inside")
        raise KeyError("x")
    assert sdl3.get_error() == ""


def test_error_scope_bridges_exception() -> None:
    with pytest.raises(ValueError, match="from python"), sdl3.error_scope(bridge=True):
        raise ValueError("from python")
    assert sdl3.get_error() == "from python"


def test_error_scope_ignores_base_exceptions() -> None:
    with pytest.raises(KeyboardInterrupt), sdl3.error_scope(bridge=True):
        raise KeyboardInterrupt("stop")
    assert sdl3.get_error() == ""


@pytest.mark.parametrize("message", ["a\0b", None])
def test_error_scope_never_replaces_the_exception(message: str | None) -> None:
    class Awkward(Exception):  # noqa: N818
        def __str__(self) -> str:
            if message is None:
                raise RuntimeError("no str")
            return message

    with pytest.raises(Awkward), sdl3.error_scope(bridge=True):
        raise Awkward
    assert sdl3.get_error() == "Awkward"


@pytest.mark.parametrize(
    ("name", "arity"),
    [
        ("copy_file", 2),
        ("rename", 2),
        ("create_dir", 1),
        ("list_dir", 1),
        ("stat", 1),
        ("remove", 1),
    ],
)
def test_filesystem_failures_report_their_own_error(tmp_path: Path, name: str, arity: int) -> None:
    blocker = tmp_path / "file"
    blocker.write_text("x")
    full = tmp_path / "full"
    full.mkdir()
    (full / "child").write_text("x")
    missing = blocker / "child"
    # create_dir cannot go below a file; remove refuses a non-empty directory.
    first = full if name == "remove" else missing
    args = (first, tmp_path / "out")[:arity]
    sdl3.set_error("stale message")
    with pytest.raises(sdl3.SdlError) as info:
        getattr(filesystem, name)(*args)
    assert str(info.value)
    assert "stale message" not in str(info.value)


@pytest.mark.parametrize("prefix", ["", "a"])
def test_truncated_multibyte_message(tmp_path: Path, prefix: str) -> None:
    # One of the two prefixes makes the message buffer split a character.
    path = tmp_path / (prefix + "é" * 100) / ("é" * 100) / ("é" * 100)
    path = path / ("é" * 100) / ("é" * 100) / ("é" * 100)
    with pytest.raises(sdl3.SdlError) as info:
        sdl3.IOStream.from_file(path, "rb")
    assert str(info.value).startswith("Couldn't open ")
    assert ("é" * 100 in str(info.value)) or sys.platform == "emscripten"  # 127 bytes there
