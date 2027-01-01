"""SDL teardown by app.run() and Device.close(), and what may outlive it.

The scenarios can crash the interpreter, so each one runs in a subprocess.
"""

from __future__ import annotations

import importlib
import os
import subprocess
import sys
from pathlib import Path

import pytest

import sdl3

NO_GPU = 77
try:
    importlib.import_module("sdl3.mixer")
    HAS_MIXER = True
except ImportError:
    HAS_MIXER = False
needs_mixer = pytest.mark.skipif(not HAS_MIXER, reason="built without SDL_mixer")
SOURCE_ROOT = Path(sdl3.__file__).resolve().parents[1]


def _run(code: str) -> None:
    env = {
        **os.environ,
        "SDL_VIDEODRIVER": "dummy",
        "SDL_AUDIODRIVER": "dummy",
        "PYTHONPATH": os.pathsep.join(
            filter(None, [str(SOURCE_ROOT), os.environ.get("PYTHONPATH")])
        ),
    }
    proc = subprocess.run(
        [sys.executable, "-X", "faulthandler", "-c", code],
        env=env,
        capture_output=True,
        text=True,
        timeout=120,
        check=False,
    )
    if proc.returncode == NO_GPU:
        pytest.skip("no GPU backend available")
    assert proc.returncode == 0, f"exit code {proc.returncode}\n{proc.stdout}\n{proc.stderr}"
    assert proc.stdout.split()[-1:] == ["finished"], proc.stdout


WAITERS = """
import threading, time
import sdl3
from sdl3 import app

for _ in range(60):
    stop = threading.Event()
    frames = []

    def wait():
        while not stop.is_set():
            sdl3.wait_event(5)

    threads = [threading.Thread(target=wait) for _ in range(3)]

    def init(argv):
        sdl3.init()
        for thread in threads:
            thread.start()

    def iterate():
        frames.append(1)
        time.sleep(0.001)
        return app.AppResult.SUCCESS if len(frames) > 8 else app.AppResult.CONTINUE

    app.run(init=init, iterate=iterate, argv=[])
    stop.set()
    for thread in threads:
        thread.join()
print("finished")
"""


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_run_ends_while_threads_wait_for_events() -> None:
    _run(WAITERS)


MIXER = """
import gc
import sdl3
from sdl3 import app, mixer

kept = []

def init(argv):
    sdl3.init()
    sdl3.init_subsystem(sdl3.INIT_AUDIO)
    kept.append(mixer.Mixer())

app.run(init=init, iterate=lambda: app.AppResult.SUCCESS, argv=[])
{after}
kept.clear()
gc.collect()
sdl3.init()
sdl3.init_subsystem(sdl3.INIT_AUDIO)
mixer.Mixer()
sdl3.quit()
print("finished")
"""


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
@needs_mixer
@pytest.mark.parametrize("after", ["", "sdl3.quit()"], ids=["drop", "quit"])
def test_mixer_outlives_app_run(after: str) -> None:
    _run(MIXER.format(after=after))


WINDOW = """
import gc
import sdl3
from sdl3 import app

kept = []

def init(argv):
    sdl3.init()
    kept.append(sdl3.Window("old", 100, 100))
    kept.append(sdl3.Renderer(kept[0], "software"))

app.run(init=init, iterate=lambda: app.AppResult.SUCCESS, argv=[])
sdl3.init()
new = sdl3.Window("new", 100, 100)
for use in (lambda: kept[0].title, lambda: kept[1].clear()):
    try:
        use()
    except ValueError:
        pass
    else:
        raise AssertionError("a handle from before the teardown is still usable")
kept.clear()
gc.collect()
assert new.title == "new"
sdl3.quit()
print("finished")
"""


@pytest.mark.skipif(sys.platform == "emscripten", reason="app.run is not supported on Emscripten")
def test_app_run_invalidates_windows() -> None:
    _run(WINDOW)


DEVICE = """
import gc, sys, weakref
import sdl3
from sdl3 import gpu, system

def make_device():
    for driver in ("dummy", "offscreen"):
        system.set_hint("SDL_VIDEO_DRIVER", driver, 2)
        try:
            sdl3.init()
            return gpu.Device()
        except sdl3.SdlError:
            sdl3.quit()
    sys.exit(77)

class Watcher:
    def __call__(self, event):
        pass

device = make_device()
watcher = Watcher()
alive = weakref.ref(watcher)
sdl3.add_event_watch(watcher)
del watcher
sdl3.quit_subsystem(sdl3.INIT_VIDEO)
assert sdl3.was_init(sdl3.INIT_VIDEO)
{close}
gc.collect()
assert not sdl3.was_init(sdl3.INIT_VIDEO)
assert alive() is None, "the watcher leaked"

sdl3.init()
seen = []
sdl3.add_event_watch(lambda event: seen.append(event.type))
sdl3.push_event(sdl3.Event(sdl3.EVENT_USER))
list(sdl3.poll_events())
assert sdl3.EVENT_USER in seen, "a new watcher is never called"
sdl3.set_event_filter(lambda event: False)
sdl3.push_event(sdl3.Event(sdl3.EVENT_USER))
assert not sdl3.has_event(sdl3.EVENT_USER), "a new filter is ignored"
sdl3.quit()
print("finished")
"""


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no processes")
@pytest.mark.parametrize("close", ["device.close()", "del device"], ids=["close", "dealloc"])
def test_event_hooks_after_device_held_video_last(close: str) -> None:
    _run(DEVICE.format(close=close))


MIXER_LAST = """
import sdl3
from sdl3 import mixer

sdl3.init_subsystem(sdl3.INIT_AUDIO)
m = mixer.Mixer()
sdl3.add_event_watch(lambda event: None)
sdl3.quit_subsystem(sdl3.INIT_AUDIO)
{close}

sdl3.init()
seen = []
sdl3.add_event_watch(lambda event: seen.append(event.type))
sdl3.push_event(sdl3.Event(sdl3.EVENT_USER))
list(sdl3.poll_events())
assert sdl3.EVENT_USER in seen, "a new watcher is never called"
sdl3.quit()
print("finished")
"""


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no processes")
@needs_mixer
@pytest.mark.parametrize("close", ["m.close()", "del m"], ids=["close", "dealloc"])
def test_event_hooks_after_mixer_held_events_last(close: str) -> None:
    _run(MIXER_LAST.format(close=close))
