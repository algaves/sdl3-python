"""Audio playback with sdl3.mixer: load, play, pause, fade, loop and stop.

Plays the generated asset tone.wav through the default playback device and
also creates a mixer with an explicit output format. The demo exits on its
own after a couple of seconds. Set SDL_AUDIODRIVER=dummy when no audio device
is available.
"""

from __future__ import annotations

import time
from pathlib import Path

import sdl3

try:
    from sdl3 import mixer
except ImportError as exc:
    print(f"sdl3.mixer is not available in this build: {exc}")
    raise SystemExit(0) from exc

TONE = Path(__file__).resolve().parent.parent / "assets" / "audio" / "tone.wav"


def demo_default_mixer() -> None:
    with mixer.Mixer() as mix:
        print(f"default mixer format (freq, format, channels): {mix.format}")
        audio = mix.load(str(TONE), predecode=True)
        try:
            print(f"tone duration: {audio.duration} sample frames, format {audio.format}")
            track = mix.play(audio, loops=0, gain=0.8, fade_in_ms=50)
            try:
                print(f"playing={track.playing} gain={track.gain:.2f}")
                time.sleep(0.15)
                track.pause()
                print(f"paused={track.paused} playing={track.playing}")
                track.resume()
                time.sleep(0.15)
                track.gain = 0.4
                print(f"resumed gain={track.gain:.2f}")
                track.stop(fade_out_ms=100)
                time.sleep(0.2)
                print(f"stopped after fade playing={track.playing}")
            finally:
                track.close()
        finally:
            audio.close()


def demo_custom_format() -> None:
    try:
        mix = mixer.Mixer(freq=48000, format=sdl3.AUDIO_F32SYS, channels=2)
    except sdl3.SdlError as exc:
        print(f"48000 Hz float mixer unavailable: {exc}")
        return
    with mix:
        print(f"custom mixer format (freq, format, channels): {mix.format}")
        audio = mix.load(str(TONE))
        try:
            track = mix.play(audio, loops=1, gain=0.5)
            try:
                time.sleep(0.25)
                print(f"looping playback active={track.playing}")
                track.stop()
            finally:
                track.close()
        finally:
            audio.close()


def main() -> None:
    try:
        sdl3.init_subsystem(sdl3.INIT_AUDIO)
    except sdl3.SdlError as exc:
        raise SystemExit(
            f"no audio device available: {exc} (headless? set SDL_AUDIODRIVER=dummy)"
        ) from exc
    try:
        demo_default_mixer()
        demo_custom_format()
        print("done")
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
