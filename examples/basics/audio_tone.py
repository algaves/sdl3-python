"""Audio: play a generated tone through the core AudioDevice.

The samples are synthesized in Python (no asset files), so this works
anywhere ``SDL_AUDIODRIVER=dummy`` or a real audio device exists. It plays
a 440 Hz sine tone for 3 seconds and then exits.
"""

import math
import struct
import time

import sdl3

CHUNK_SECONDS = 0.05
FREQ_HZ = 440.0
DURATION_SECONDS = 3.0
VOLUME = 0.5


def sample(phase: float) -> float:
    """Return one normalized sine sample in [-1, 1] for the given phase."""
    return math.sin(2.0 * math.pi * phase)


def main() -> None:
    try:
        sdl3.init_subsystem(sdl3.INIT_AUDIO)
    except sdl3.SdlError as exc:
        raise SystemExit(
            f"no audio device available: {exc} (headless? set SDL_AUDIODRIVER=dummy)"
        ) from exc
    freq = 48000
    device = sdl3.AudioDevice(freq=freq, format=sdl3.AUDIO_S16SYS, channels=2)
    try:
        print(
            f"playing sine tone at {FREQ_HZ:.1f} Hz for {DURATION_SECONDS:.1f}s "
            f"(SDL audio format {hex(device.format)}, {device.frequency} Hz, "
            f"{device.channels} channels)"
        )

        started = time.perf_counter()
        samples_per_chunk = int(freq * CHUNK_SECONDS)
        phase = 0.0
        while time.perf_counter() - started < DURATION_SECONDS:
            frames = bytearray()
            step = FREQ_HZ / freq
            for _ in range(samples_per_chunk):
                value = int(VOLUME * sample(phase) * 32767.0)
                frames += struct.pack("<hh", value, value)
                phase += step
                phase -= int(phase)  # keep phase in [0, 1)
            device.queue(bytes(frames))
            time.sleep(CHUNK_SECONDS / 2)
        print("done")
    finally:
        device.close()
        sdl3.quit()


if __name__ == "__main__":
    main()
