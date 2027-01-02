"""File dialogs and system trays.

None of these tests may show anything on the desktop they run on:

* Dialogs use SDL's zenity backend with a fake ``zenity`` that is alone on PATH.
* Trays are only created on a display server and a D-Bus daemon of their own.
* Everything else the libraries could find (the desktop session's sockets live in
  XDG_RUNTIME_DIR, and are used even if DISPLAY and the like are unset) is hidden.

SDL remembers the dialog backend it found, so each scenario runs in a subprocess.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import textwrap
import time
from pathlib import Path
from typing import Iterator

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import ui

UNAVAILABLE = 77
SOURCE_ROOT = Path(sdl3.__file__).resolve().parents[1]
linux_only = pytest.mark.skipif(not sys.platform.startswith("linux"), reason="Linux only")

# What happens depends on the name in --filename.
FAKE_ZENITY = r"""
import json, os, sys, time
args = sys.argv[1:]
if args == ["--version"]:
    print("3.44.0")
    sys.exit(0)
with open(os.environ["ZENITY_LOG"], "a") as log:
    log.write(json.dumps(args) + "\n")
name = ""
if "--filename" in args:
    name = args[args.index("--filename") + 1].rstrip("/").rpartition("/")[2]
out = {
    "one": b"/tmp/one.png\n",
    "many": b"/tmp/a.png\n/tmp/with space.png\n",
    "bytes": b"/tmp/\xff\xc3\xa9.png\n",
    "slow": b"/tmp/slow.png\n",
    "forever": b"/tmp/late.png\n",
}.get(name, b"")
time.sleep({"slow": 0.4, "forever": 2.0}.get(name, 0.0))
sys.stdout.buffer.write(out)
sys.stdout.flush()
sys.exit(0 if out else 1 if name == "cancel" else 2)
"""

PRELUDE = f"""
import asyncio, gc, json, os, sys, threading, time, weakref
from pathlib import Path
import sdl3
from sdl3 import app, ui

try:
    sdl3.init()
except sdl3.SdlError:
    sys.exit({UNAVAILABLE})  # built without the offscreen driver

calls = []
def on_pick(paths, index):
    calls.append((paths, index))

def pump_until(condition, timeout=20):
    end = time.monotonic() + timeout
    while not condition():
        assert time.monotonic() < end, "timed out"
        sdl3.pump_events()
        time.sleep(0.005)
"""


def _isolated_env(tmp_path: Path) -> dict[str, str]:
    runtime = tmp_path / "run"
    runtime.mkdir(mode=0o700, exist_ok=True)
    env = {
        key: value
        for key, value in os.environ.items()
        if not key.startswith(("DISPLAY", "WAYLAND", "DBUS", "XDG_", "GTK", "GDK", "SDL_"))
    }
    env.update(
        {
            "HOME": str(tmp_path),
            "XDG_RUNTIME_DIR": str(runtime),
            "XDG_CACHE_HOME": str(tmp_path / "cache"),
            "XDG_CONFIG_HOME": str(tmp_path / "config"),
            "XDG_DATA_HOME": str(tmp_path / "data"),
            "DBUS_SESSION_BUS_ADDRESS": f"unix:path={runtime}/no-bus",
            "GDK_BACKEND": "broadway",  # a browser-based display, never a real one
            "BROADWAY_DISPLAY": ":97",
            "NO_AT_BRIDGE": "1",
            "GSETTINGS_BACKEND": "memory",
            "SDL_VIDEODRIVER": "offscreen",
            "SDL_AUDIODRIVER": "dummy",
            "SDL_FILE_DIALOG_DRIVER": "zenity",
            "PYTHONDONTWRITEBYTECODE": "1",
            "PYTHONPATH": os.pathsep.join(
                filter(None, [str(SOURCE_ROOT), os.environ.get("PYTHONPATH")])
            ),
        }
    )
    return env


def _run(code: str, env: dict[str, str], *launcher: str) -> str:
    source = PRELUDE + textwrap.dedent(code) + "\nprint('finished')\n"
    proc = subprocess.run(
        [*launcher, sys.executable, "-X", "faulthandler", "-c", source],
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
        check=False,
    )
    if proc.returncode == UNAVAILABLE:
        pytest.skip(proc.stdout.strip() or "no offscreen video driver")
    assert proc.returncode == 0, f"exit code {proc.returncode}\n{proc.stdout}\n{proc.stderr}"
    assert proc.stdout.split()[-1:] == ["finished"], proc.stdout
    return proc.stderr


@pytest.fixture
def dialog_env(tmp_path: Path) -> dict[str, str]:
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    zenity = bin_dir / "zenity"
    zenity.write_text(f"#!{sys.executable}\n{FAKE_ZENITY}", encoding="utf-8")
    zenity.chmod(0o755)
    env = _isolated_env(tmp_path)
    env["PATH"] = str(bin_dir)
    env["ZENITY_LOG"] = str(tmp_path / "zenity.log")
    return env


# ---- Anywhere ----


@pytest.mark.skipif(os.environ["SDL_VIDEODRIVER"] != "dummy", reason="needs the dummy driver")
def test_dummy_driver_is_not_supported() -> None:
    sdl3.init()
    try:
        assert ui.tray_supported() is False
        for show in (ui.open_file_dialog, ui.save_file_dialog, ui.open_folder_dialog):
            with pytest.raises(NotImplementedError):
                show(lambda _paths, _index: None)
        with pytest.raises(NotImplementedError):
            ui.Tray()
    finally:
        sdl3.quit()


@pytest.mark.parametrize("pattern", ["", "png;", ";png", "a;;b", "*.png", "*;png", "p ng", "png\n"])
def test_invalid_filter_pattern(pattern: str) -> None:
    with pytest.raises(ValueError, match="pattern"):
        ui.open_file_dialog(lambda _paths, _index: None, filters=[("Name", pattern)])


def test_callback_must_be_callable() -> None:
    with pytest.raises(TypeError):
        ui.open_file_dialog(None)  # type: ignore[arg-type]


# ---- Dialogs ----


@linux_only
def test_dialog_results(dialog_env: dict[str, str]) -> None:
    _run(
        """
        window = sdl3.Window("parent", 64, 64)
        ui.open_file_dialog(
            on_pick,
            window=window,
            filters=[("Images|all", "png;jpg"), ("All", "*")],
            default_location=Path("/tmp/one"),
        )
        assert calls == []  # never from inside the call
        pump_until(lambda: calls)
        assert calls == [([Path("/tmp/one.png")], -1)], calls

        calls.clear()
        ui.open_file_dialog(on_pick, default_location="/tmp/many", allow_many=True)
        pump_until(lambda: calls)
        assert calls == [([Path("/tmp/a.png"), Path("/tmp/with space.png")], -1)], calls

        calls.clear()
        ui.save_file_dialog(on_pick, filters=[("PNG", "png")], default_location="/tmp/bytes")
        pump_until(lambda: calls)
        assert os.fsencode(calls[0][0][0]) == b"/tmp/\\xff\\xc3\\xa9.png"

        calls.clear()
        ui.open_folder_dialog(on_pick, default_location="/tmp/cancel", allow_many=True)
        pump_until(lambda: calls)
        assert calls == [([], -1)], calls

        log = [json.loads(line) for line in open(os.environ["ZENITY_LOG"])]
        common = ["--file-selection", "--separator=\\n"]
        assert log[0][:4] == [*common, "--filename", "/tmp/one"]
        assert log[0][4] == "--file-filter=Images/all | *.[pP][nN][gG] *.[jJ][pP][gG]", log[0]
        assert log[0][5] == "--file-filter=All | *.*", log[0]
        assert log[1] == [*common, "--multiple", "--filename", "/tmp/many"]
        assert log[2][2:4] == ["--save", "--confirm-overwrite"]
        assert log[3] == [*common, "--multiple", "--directory", "--filename", "/tmp/cancel/"]
        """,
        dialog_env,
    )


@linux_only
def test_dialog_error_reaches_callback_and_caller(dialog_env: dict[str, str]) -> None:
    _run(
        """
        for function in (sdl3.pump_events, sdl3.poll_event, lambda: sdl3.wait_event(5000)):
            calls.clear()
            ui.open_file_dialog(on_pick, default_location="/tmp/fail")
            try:
                while not calls:
                    function()
            except sdl3.SdlError as exc:
                assert "zenity" in str(exc), exc
            else:
                raise AssertionError("no SdlError")
            assert calls == [(None, -1)], calls
        """,
        dialog_env,
    )


@linux_only
def test_dialog_error_keeps_queued_event(dialog_env: dict[str, str]) -> None:
    dialog_env["PATH"] = str(Path(dialog_env["PATH"]).parent / "nothing")
    _run(
        """
        sdl3.flush_events()
        sdl3.push_event(sdl3.Event(sdl3.EVENT_USER, code=7))
        ui.open_file_dialog(on_pick)
        try:
            sdl3.poll_event()
        except sdl3.SdlError:
            pass
        else:
            raise AssertionError("no SdlError")
        event = sdl3.poll_event()
        assert event.type == sdl3.EVENT_USER and event.code == 7
        """,
        dialog_env,
    )


@linux_only
def test_dialog_without_backend(dialog_env: dict[str, str]) -> None:
    """SDL reports this from inside the Show call."""
    dialog_env["PATH"] = str(Path(dialog_env["PATH"]).parent / "nothing")
    _run(
        """
        ui.save_file_dialog(on_pick)
        assert calls == []
        try:
            sdl3.pump_events()
        except sdl3.SdlError as exc:
            assert "driver" in str(exc), exc
        else:
            raise AssertionError("no SdlError")
        assert calls == [(None, -1)]
        sdl3.pump_events()  # reported once
        """,
        dialog_env,
    )


@linux_only
def test_blocked_wait_event_runs_callback(dialog_env: dict[str, str]) -> None:
    _run(
        """
        sdl3.flush_events()
        threads = []
        def on_slow(paths, index):
            threads.append(threading.get_ident())
            on_pick(paths, index)
            sdl3.push_event(sdl3.Event(sdl3.EVENT_USER, code=1))
        ui.open_file_dialog(on_slow, default_location="/tmp/slow")
        event = sdl3.wait_event(20000)
        assert event is not None and event.type == sdl3.EVENT_USER
        assert calls == [([Path("/tmp/slow.png")], -1)]
        assert threads == [threading.get_ident()]
        """,
        dialog_env,
    )


@linux_only
def test_callback_exceptions(dialog_env: dict[str, str]) -> None:
    _run(
        """
        unraisable = []
        sys.unraisablehook = lambda info: unraisable.append(info.exc_type)
        def fail(paths, index):
            raise LookupError
        ui.open_file_dialog(fail, default_location="/tmp/one")
        pump_until(lambda: unraisable)
        assert unraisable == [LookupError]

        def leave(paths, index):
            sys.exit(3)
        ui.open_file_dialog(leave, default_location="/tmp/one")
        try:
            pump_until(lambda: False)
        except SystemExit as exc:
            assert exc.code == 3

        # A callback may show another dialog and wait for it.
        def nested(paths, index):
            ui.open_file_dialog(on_pick, default_location="/tmp/one")
            pump_until(lambda: calls)
            calls.append("outer")
        ui.open_file_dialog(nested, default_location="/tmp/cancel")
        pump_until(lambda: len(calls) == 2)
        assert calls == [([Path("/tmp/one.png")], -1), "outer"], calls
        """,
        dialog_env,
    )


@linux_only
def test_dialog_outlives_quit_and_releases_callback(dialog_env: dict[str, str]) -> None:
    _run(
        """
        class Callback:
            def __call__(self, paths, index):
                on_pick(paths, index)
        callback = Callback()
        alive = weakref.ref(callback)
        ui.open_file_dialog(callback, default_location="/tmp/slow")
        del callback
        gc.collect()
        assert alive() is not None
        sdl3.quit()
        sdl3.init()
        pump_until(lambda: calls)
        assert calls == [([Path("/tmp/slow.png")], -1)]
        gc.collect()
        assert alive() is None
        """,
        dialog_env,
    )


@linux_only
def test_exit_with_open_dialog(dialog_env: dict[str, str]) -> None:
    _run(
        """
        ui.open_file_dialog(on_pick, default_location="/tmp/slow")
        ui.open_file_dialog(on_pick, default_location="/tmp/cancel")
        time.sleep(0.2)
        sdl3.quit()
        """,
        dialog_env,
    )


@linux_only
def test_dialog_arguments(dialog_env: dict[str, str]) -> None:
    _run(
        """
        def raises(kind, function, *args, **kwargs):
            try:
                function(*args, **kwargs)
            except kind:
                return
            raise AssertionError(f"{kind} not raised")

        raises(TypeError, ui.open_file_dialog, on_pick, window=object())
        raises(ValueError, ui.open_file_dialog, on_pick, default_location="a\\0b")
        raises(ValueError, ui.open_file_dialog, on_pick, filters=[("a\\0b", "png")])
        raises(TypeError, ui.open_file_dialog, on_pick, filters=[(1, "png")])
        window = sdl3.Window("closed", 64, 64)
        window.close()
        raises(ValueError, ui.open_file_dialog, on_pick, window=window)

        errors = []
        def other_thread():
            try:
                ui.open_file_dialog(on_pick)
            except RuntimeError as exc:
                errors.append(type(exc))
        thread = threading.Thread(target=other_thread)
        thread.start()
        thread.join()
        assert errors == [RuntimeError]

        sdl3.quit()
        raises(sdl3.SdlError, ui.open_file_dialog, on_pick)
        sdl3.pump_events()
        assert calls == [] and not os.path.exists(os.environ["ZENITY_LOG"])
        """,
        dialog_env,
    )


@linux_only
def test_await_dialogs(dialog_env: dict[str, str]) -> None:
    _run(
        """
        async def main():
            result = await ui.open_file_dialog_async(default_location="/tmp/one")
            assert result == ([Path("/tmp/one.png")], -1)
            assert result.paths[0].name == "one.png" and result.filter_index == -1
            assert (await ui.save_file_dialog_async(default_location="/tmp/cancel")).paths == []

            # Errors reach the task that awaits the dialog, and no other.
            ui.open_file_dialog(on_pick, default_location="/tmp/fail")
            results = await asyncio.gather(
                ui.open_file_dialog_async(default_location="/tmp/fail"),
                ui.open_folder_dialog_async(default_location="/tmp/slow"),
                return_exceptions=True,
            )
            assert type(results[0]) is sdl3.SdlError and "zenity" in str(results[0])
            assert results[1].paths == [Path("/tmp/slow.png")]
            assert calls == []
            try:
                pump_until(lambda: calls)
            except sdl3.SdlError:
                pass
            else:
                raise AssertionError("no SdlError")
            assert calls == [(None, -1)]

            task = asyncio.ensure_future(ui.open_file_dialog_async(default_location="/tmp/fail"))
            await asyncio.sleep(0)
            task.cancel()
            try:
                await task
            except asyncio.CancelledError:
                pass
            await asyncio.sleep(0.5)
            sdl3.pump_events()  # discarded, not raised

            task = asyncio.ensure_future(ui.open_file_dialog_async(default_location="/tmp/forever"))
            await asyncio.sleep(0.05)
            sdl3.quit()
            try:
                await asyncio.wait_for(task, 1)
            except sdl3.SdlError as exc:
                assert "shut down" in str(exc)
            else:
                raise AssertionError("no SdlError")
        asyncio.run(main())
        """,
        dialog_env,
    )


@linux_only
def test_app_run_dispatches(dialog_env: dict[str, str]) -> None:
    _run(
        """
        def init(argv):
            sdl3.init()
            ui.open_file_dialog(on_pick, default_location="/tmp/one")
        def iterate():
            time.sleep(0.005)
            return app.AppResult.SUCCESS if calls else app.AppResult.CONTINUE
        assert app.run(init=init, iterate=iterate, argv=[]) == app.AppResult.SUCCESS
        assert calls == [([Path("/tmp/one.png")], -1)]

        calls.clear()
        def init_failing(argv):
            sdl3.init()
            ui.open_file_dialog(on_pick, default_location="/tmp/fail")
        try:
            app.run(init=init_failing, iterate=lambda: app.AppResult.CONTINUE, argv=[])
        except sdl3.SdlError as exc:
            assert "zenity" in str(exc)
        else:
            raise AssertionError("no SdlError")
        assert calls == [(None, -1)]
        """,
        dialog_env,
    )


# ---- Trays ----

TRAY_PRELUDE = f"""
try:
    ui.Tray().close()
except (sdl3.SdlError, NotImplementedError) as exc:
    print("no tray:", exc)
    sys.exit({UNAVAILABLE})
sdl3.flush_events()

def raises(kind, function, *args, **kwargs):
    try:
        function(*args, **kwargs)
    except kind as exc:
        assert type(exc) is kind, repr(exc)
        return
    raise AssertionError(f"{{kind}} not raised")
"""

BUS_CONFIG = """<!DOCTYPE busconfig PUBLIC
 "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
  <listen>unix:dir={runtime}</listen>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
"""


@pytest.fixture
def run_tray(tmp_path: Path) -> Iterator[object]:
    """Run code with a display server and a message bus that nobody else uses."""
    broadwayd = shutil.which("broadwayd") or shutil.which("gtk3-broadwayd")
    dbus = shutil.which("dbus-run-session")
    if not sys.platform.startswith("linux") or not broadwayd or not dbus:
        pytest.skip("needs broadwayd and dbus-run-session")
    env = _isolated_env(tmp_path)
    runtime = env["XDG_RUNTIME_DIR"]
    config = tmp_path / "bus.conf"
    config.write_text(BUS_CONFIG.format(runtime=runtime), encoding="utf-8")
    server = subprocess.Popen(
        [broadwayd, "--unixsocket", f"{runtime}/http", env["BROADWAY_DISPLAY"]],
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    try:
        deadline = time.monotonic() + 10
        while not Path(runtime, "http").exists():
            if server.poll() is not None or time.monotonic() > deadline:
                pytest.skip("broadwayd does not start")
            time.sleep(0.02)
        yield lambda code: _run(
            TRAY_PRELUDE + textwrap.dedent(code), env, dbus, f"--config-file={config}", "--"
        )
    finally:
        server.kill()
        server.wait()


def test_tray_menu(run_tray) -> None:  # noqa: ANN001
    run_tray(
        """
        log = []
        icon = sdl3.Surface(16, 16)
        with ui.Tray(icon, tooltip="App") as tray:
            assert (tray.icon, tray.tooltip, tray.menu, tray.closed) == (icon, "App", None, False)
            menu = tray.create_menu()
            assert tray.menu is menu and menu.entry is None
            raises(ValueError, tray.create_menu)
            button = menu.add_button("Show", on_click=lambda: log.append("show"))
            toggle = menu.add_checkbox("Muted", checked=True, on_click=lambda: log.append("mute"))
            line = menu.add_separator()
            sub = menu.add_submenu("Recent")
            level = sub.add_button("level1.map", on_click=lambda: log.append("level"))
            first = menu.add_button("First", enabled=False, index=0)
            assert menu.entries == (first, button, toggle, line, sub.entry)
            assert [entry.label for entry in menu.entries] == [
                "First", "Show", "Muted", None, "Recent"]
            assert [entry.enabled for entry in (first, button)] == [False, True]
            assert sub.entry.submenu is sub and level.menu is sub and sub.entry.menu is menu
            raises(IndexError, menu.add_button, "x", index=6)
            raises(IndexError, menu.add_button, "x", index=-1)
            raises(TypeError, menu.add_button, None)
            raises(TypeError, menu.add_button, "x", on_click=1)
            raises(TypeError, setattr, tray, "icon", object())

            button.label = "Hide"
            button.enabled = False
            toggle.checked = False
            assert (button.label, button.enabled, toggle.checked) == ("Hide", False, False)
            raises(ValueError, setattr, button, "checked", True)
            raises(ValueError, setattr, line, "label", "x")
            raises(ValueError, setattr, line, "on_click", print)
            raises(ValueError, setattr, sub.entry, "on_click", print)
            tray.tooltip = "Running"
            tray.icon = sdl3.Surface(8, 8)
            tray.icon = None
            assert tray.tooltip == "Running" and tray.icon is None

            for entry in (button, toggle, level, first, line):
                entry.click()
            assert toggle.checked and log == []
            sdl3.pump_events()
            assert log == ["show", "mute", "level"], log
            log.clear()

            button.on_click = lambda: log.append("new")
            button.click()
            assert sdl3.wait_event(100) is None and log == ["new"]
            button.on_click = None
            assert button.on_click is None
            button.click()
            sdl3.pump_events()
            assert log == ["new"]
        assert tray.closed and menu.entries == ()
        tray.close()
        """
    )


def test_tray_removal_and_lifetime(run_tray) -> None:  # noqa: ANN001
    run_tray(
        """
        class Click:
            def __init__(self, log): self.log = log
            def __call__(self): self.log.append("click")
        log = []
        def tracked():
            click = Click(log)
            refs.append(weakref.ref(click))
            return click
        refs = []
        alive = lambda: [ref() is not None for ref in refs]

        tray = ui.Tray()
        menu = tray.create_menu()
        sub = menu.add_submenu("a")
        deep = sub.add_submenu("b")
        leaf = deep.add_button("leaf", tracked())
        kept = menu.add_button("kept", tracked())
        gc.collect()
        assert alive() == [True, True]
        leaf.click()
        kept.click()
        sub.entry.remove()
        assert menu.entries == (kept,)
        assert alive() == [False, True]
        sdl3.pump_events()
        assert log == ["click"]  # the click on the removed entry is dropped
        for entry in (leaf, deep.entry, sub.entry):
            raises(ValueError, entry.click)
            raises(ValueError, entry.remove)
            raises(ValueError, getattr, entry, "label")
        raises(ValueError, deep.add_button, "x")
        raises(ValueError, sub.add_submenu, "x")

        # A callback may remove its own entry, or close the tray.
        def remove_self():
            kept.remove()
            menu.add_button("close", tray.close).click()
        kept.on_click = remove_self
        kept.click()
        pump_until(lambda: tray.closed)
        raises(ValueError, menu.add_button, "x")
        raises(ValueError, tray.create_menu)
        raises(ValueError, setattr, tray, "tooltip", "x")

        # quit() closes trays and releases their callbacks.
        refs.clear()
        tray = ui.Tray()
        entry = tray.create_menu().add_button("x", tracked())
        entry.click()
        sdl3.quit()
        assert tray.closed and alive() == [False]
        raises(ValueError, entry.click)
        tray.close()
        sdl3.init()
        log.clear()
        sdl3.pump_events()
        assert log == []

        # Dropping every reference closes it, even in a cycle through a callback.
        refs.clear()
        tray = ui.Tray()
        menu = tray.create_menu()
        click = tracked()
        click.tray = tray
        menu.add_button("x", click)
        del tray, menu, click
        gc.collect()
        assert alive() == [False]
        assert not os.listdir(os.path.join(os.environ["XDG_CACHE_HOME"], "SDL"))

        # An entry keeps its tray open.
        entry = ui.Tray().create_menu().add_checkbox("x")
        gc.collect()
        entry.checked = True
        assert entry.checked
        """
    )


def test_tray_threads(run_tray) -> None:  # noqa: ANN001
    run_tray(
        """
        tray = ui.Tray()
        button = tray.create_menu().add_button("x", lambda: None)
        errors = []
        def work():
            for function in (ui.Tray, tray.close, button.click, tray.create_menu):
                try:
                    function()
                except RuntimeError as exc:
                    errors.append(type(exc))
        thread = threading.Thread(target=work)
        thread.start()
        thread.join()
        assert errors == [RuntimeError] * 4 and not tray.closed

        # Collected on another thread, it is destroyed by the next pump.
        icons = os.path.join(os.environ["XDG_CACHE_HOME"], "SDL")
        holder = [tray]
        del tray, button
        def drop():
            holder.clear()
            gc.collect()
        thread = threading.Thread(target=drop)
        thread.start()
        thread.join()
        assert os.listdir(icons)
        sdl3.pump_events()
        assert not os.listdir(icons)
        """
    )


def test_tray_in_app_run(run_tray) -> None:  # noqa: ANN001
    run_tray(
        """
        state = {}
        def init(argv):
            sdl3.init()
            state["tray"] = tray = ui.Tray()
            tray.create_menu().add_button("Quit", lambda: sys.exit(5)).click()
        try:
            app.run(init=init, iterate=lambda: app.AppResult.CONTINUE, argv=[])
        except SystemExit as exc:
            assert exc.code == 5
        else:
            raise AssertionError("no SystemExit")
        assert state["tray"].closed
        """
    )
