Playing synthesized audio
=========================

This tutorial demonstrates opening an :class:`sdl3.AudioDevice` and streaming
PCM audio synthesized in Python (no asset files required). The complete script
lives at ``examples/basics/audio_tone.py``.

1. Initialize the audio subsystem
---------------------------------

Use :func:`sdl3.init_subsystem` with :data:`sdl3.INIT_AUDIO`. Catch
:class:`sdl3.SdlError` if the host has no audio device:

.. code-block:: python

   import sdl3

   try:
       sdl3.init_subsystem(sdl3.INIT_AUDIO)
   except sdl3.SdlError as exc:
       raise SystemExit(
           f"no audio device available: {exc} "
           "(headless? set SDL_AUDIODRIVER=dummy)"
       ) from exc

2. Open an ``AudioDevice``
--------------------------

Request a sample rate, format (one of ``AUDIO_*``), and channel count. After
opening the device, inspect the read-only properties
:attr:`~sdl3.AudioDevice.frequency`, :attr:`~sdl3.AudioDevice.format`, and
:attr:`~sdl3.AudioDevice.channels` to see the negotiated parameters:

.. code-block:: python

   device = sdl3.AudioDevice(
       freq=48000,
       format=sdl3.AUDIO_S16SYS,
       channels=2,
   )
   print(device.frequency, hex(device.format), device.channels)

``AudioDevice`` also works as a context manager (``with sdl3.AudioDevice(...)
as device:``) so the device is closed automatically on exit.

3. Generate and queue PCM chunks
--------------------------------

For :data:`sdl3.AUDIO_S16SYS` stereo audio, each frame consists of two signed
16-bit integers packed with ``struct.pack("<hh", left, right)``. Pass any
bytes-like object (``bytes``, ``bytearray``, or ``memoryview``) to
:meth:`AudioDevice.queue() <sdl3.AudioDevice.queue>`:

.. code-block:: python

   import math
   import struct
   import time

   CHUNK_SECONDS = 0.05
   FREQ_HZ = 440.0
   DURATION_SECONDS = 3.0
   VOLUME = 0.5

   def play_tone(device: sdl3.AudioDevice) -> None:
       rate = device.frequency
       samples_per_chunk = int(rate * CHUNK_SECONDS)
       phase = 0.0
       step = FREQ_HZ / rate
       started = time.perf_counter()

       while time.perf_counter() - started < DURATION_SECONDS:
           frames = bytearray()
           for _ in range(samples_per_chunk):
               s = math.sin(2.0 * math.pi * phase)
               value = int(VOLUME * s * 32767.0)
               frames += struct.pack("<hh", value, value)
               phase += step
               phase -= int(phase)
           device.queue(bytes(frames))
           time.sleep(CHUNK_SECONDS / 2)

Always close the device with :meth:`AudioDevice.close()
<sdl3.AudioDevice.close>` (or a ``with`` block) and call :func:`sdl3.quit` in
a ``finally`` block.

Next steps
----------

Continue to :doc:`building_pong` to combine windowing, input, physics, and
synthesized audio into a complete game.
