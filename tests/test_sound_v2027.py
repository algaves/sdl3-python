"""sdl3.sound (SDL_sound). The audio files are generated in memory."""

from __future__ import annotations

import os
import struct
import threading

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

from typing import TYPE_CHECKING

import pytest

import sdl3

if TYPE_CHECKING:
    from collections.abc import Callable, Iterator
    from pathlib import Path

try:
    from sdl3 import sound
except ImportError as exc:
    pytest.skip(str(exc), allow_module_level=True)

FREQ = 8000
# 1 s of a 16-bit ramp; long enough to seek in and to span many chunks
VALUES = [(i % 200) * 100 - 10000 for i in range(FREQ)]
PCM = struct.pack(f"<{FREQ}h", *VALUES)
PCM_BE = struct.pack(f">{FREQ}h", *VALUES)


def chunk(tag: bytes, body: bytes, order: str = "<") -> bytes:
    return tag + struct.pack(order + "I", len(body)) + body + b"\0" * (len(body) & 1)


def riff(fmt: bytes, data: bytes, extra: bytes = b"") -> bytes:
    return chunk(b"RIFF", b"WAVE" + chunk(b"fmt ", fmt) + extra + chunk(b"data", data))


def wav(
    data: bytes = PCM, tag: int = 1, channels: int = 1, bits: int = 16, freq: int = FREQ
) -> bytes:
    align = channels * bits // 8
    return riff(struct.pack("<HHIIHH", tag, channels, freq, freq * align, align, bits), data)


def wav_adpcm(blocks: int = 8) -> bytes:
    coefs = [(256, 0), (512, -256), (0, 0), (192, 64), (240, 0), (460, -208), (392, -232)]
    align, per_block = 256, 500
    fmt = struct.pack("<HHIIHHHHH", 2, 1, FREQ, 4096, align, 4, 32, per_block, len(coefs))
    fmt += b"".join(struct.pack("<hh", *c) for c in coefs)
    block = struct.pack("<Bhhh", 0, 16, 0, 0) + bytes(align - 7)
    fact = chunk(b"fact", struct.pack("<I", per_block * blocks))
    return riff(fmt, block * blocks, fact)


def aiff() -> bytes:
    # 80-bit float 8000.0
    rate = bytes([0x40, 0x0B, 0xFA, 0, 0, 0, 0, 0, 0, 0])
    comm = struct.pack(">hIh", 1, FREQ, 16) + rate
    ssnd = struct.pack(">II", 0, 0) + PCM_BE
    return chunk(b"FORM", b"AIFF" + chunk(b"COMM", comm, ">") + chunk(b"SSND", ssnd, ">"), ">")


def au() -> bytes:
    return b".snd" + struct.pack(">IIIII", 24, len(PCM_BE), 3, FREQ, 1) + PCM_BE


def voc() -> bytes:
    body = bytes([256 - 1000000 // FREQ, 0]) + bytes(range(256)) * 4
    header = b"Creative Voice File\x1a" + struct.pack("<HHH", 26, 0x010A, 0x1129)
    return header + b"\x01" + struct.pack("<I", len(body))[:3] + body + b"\0"


def crc(data: bytes, poly: int, bits: int) -> int:
    value = 0
    for byte in data:
        value ^= byte << (bits - 8)
        for _ in range(8):
            value <<= 1
            if value >> bits:
                value ^= (1 << bits) | poly
    return value


def flac(blocks: int = 4, block_size: int = 1024) -> tuple[bytes, bytes]:
    """16-bit mono FLAC made of verbatim (uncompressed) subframes."""
    total = blocks * block_size
    info = struct.pack(">HH", block_size, block_size) + bytes(6)
    info += struct.pack(">Q", (FREQ << 44) | (0 << 41) | (15 << 36) | total) + bytes(16)
    out = b"fLaC" + b"\x80\x00\x00\x22" + info
    for i in range(blocks):
        # sync, block size 1024, rate from STREAMINFO, mono, 16 bits, frame number
        head = bytes([0xFF, 0xF8, 0xA0, 0x08, i])
        head += bytes([crc(head, 0x07, 8)])
        part = PCM_BE[i * block_size * 2 : (i + 1) * block_size * 2]
        frame = head + b"\x02" + part
        out += frame + struct.pack(">H", crc(frame, 0x8005, 16))
    return out, PCM[: total * 2]


def widen(pcm16: bytes) -> bytes:
    return b"".join(b"\0\0" + pcm16[i : i + 2] for i in range(0, len(pcm16), 2))


def au_ulaw() -> bytes:
    return b".snd" + struct.pack(">IIIII", 24, 4000, 1, FREQ, 1) + bytes(4000)


def mp3(frames: int = 20) -> bytes:
    """Silent 128 kbit/s, 44.1 kHz stereo MPEG-1 layer III frames."""
    return (b"\xff\xfb\x90\x00" + bytes(413)) * frames


def mod() -> bytes:
    """A 4 channel ProTracker module: one sample, one empty pattern."""
    sample = struct.pack(">22sHBBHH", b"square", 32, 0, 64, 0, 32)
    empty = struct.pack(">22sHBBHH", b"", 0, 0, 0, 0, 1)
    header = bytes(20) + sample + empty * 30 + bytes([1, 127]) + bytes(128) + b"M.K."
    pattern = bytearray(1024)
    pattern[0:4] = bytes([0x01, 0xAC, 0x10, 0x00])  # sample 1 at period 428
    return header + bytes(pattern) + (b"\x40" * 32 + b"\xc0" * 32)


@pytest.fixture(autouse=True)
def _quit() -> Iterator[None]:
    yield
    sdl3.quit()


def test_decoders_are_permissively_licensed() -> None:
    extensions = {e.upper() for _, exts in sound.get_decoders() for e in exts}
    assert {"WAV", "AIFF", "AU", "VOC", "FLAC", "OGG", "MP3", "MOD"} <= extensions
    assert not extensions & {"MID", "MIDI", "SHN", "RAW"}


@pytest.mark.parametrize(
    ("data", "ext", "expected", "format_name"),
    [
        (wav(), "wav", PCM, "SDL_AUDIO_S16LE"),
        (aiff(), "aiff", PCM_BE, "SDL_AUDIO_S16BE"),
        (au(), "au", PCM_BE, "SDL_AUDIO_S16BE"),
        (voc(), "voc", bytes(range(256)) * 4, "SDL_AUDIO_U8"),
        # SDL_sound decodes FLAC to 32 bits: the 16-bit samples are the high half
        (flac()[0], "flac", widen(flac()[1]), "SDL_AUDIO_S32LE"),
    ],
    ids=["wav", "aiff", "au", "voc", "flac"],
)
@pytest.mark.parametrize("hint", [True, False], ids=["ext", "sniffed"])
def test_lossless_formats(
    data: bytes, ext: str, expected: bytes, format_name: str, hint: bool
) -> None:
    with sound.Sample.from_bytes(data, ext=ext if hint else None) as sample:
        assert (sample.channels, sample.freq) == (1, FREQ)
        if format_name:
            assert sample.format == getattr(sdl3, format_name)
        assert sample.decode_all() == expected
        assert sample.eof
        assert sample.read() == b""
        assert sample.decode_all() == b""


@pytest.mark.parametrize(
    ("data", "ext", "channels", "freq"),
    [
        (wav(struct.pack("<4000f", *[0.5] * 4000), tag=3, bits=32), "wav", 1, FREQ),
        (au_ulaw(), "au", 1, FREQ),
        (wav_adpcm(), "wav", 1, FREQ),
        (mp3(), "mp3", 2, 44100),
        (mod(), "mod", 2, None),
    ],
    ids=["float", "ulaw", "adpcm", "mp3", "mod"],
)
def test_lossy_and_other_formats(data: bytes, ext: str, channels: int, freq: int | None) -> None:
    with sound.Sample.from_bytes(data, ext=ext, buffer_size=1000) as sample:
        assert sample.channels == channels
        assert freq is None or sample.freq == freq
        frame = sdl3_framesize(sample)
        chunks = []
        for part in sample:
            assert 0 < len(part) <= sample.buffer_size
            assert len(part) % frame == 0
            chunks.append(part)
            assert len(chunks) < 20000
        assert chunks
        assert sample.eof


def sdl3_framesize(sample: sound.Sample) -> int:
    return (sample.format & 0xFF) // 8 * sample.channels


@pytest.mark.parametrize("size", [1, 3, 999, 4096])
def test_buffer_size_is_whole_frames(size: int) -> None:
    with sound.Sample.from_bytes(wav(channels=2), buffer_size=size) as sample:
        assert sample.buffer_size >= size
        assert sample.buffer_size % 4 == 0
        assert b"".join(sample) == PCM


def test_path_seek_rewind(tmp_path: Path) -> None:
    path = tmp_path / "ramp.wav"
    path.write_bytes(wav())
    for source in (path, str(path), os.fsencode(path)):
        with sound.Sample(source, buffer_size=512) as sample:
            assert sample.duration == 1000
            assert sample.can_seek
            assert sample.decoder
            assert "freq=8000" in repr(sample)
            assert sample.read() == PCM[:512]
            sample.seek(500)
            assert sample.decode_all() == PCM[FREQ:]
            assert sample.eof
            sample.seek(250)
            assert not sample.eof
            assert sample.read() == PCM[4000:4512]
            sample.rewind()
            assert sample.decode_all() == PCM


def test_decode_file(tmp_path: Path) -> None:
    path = tmp_path / "ramp.au"
    path.write_bytes(au())
    decoded = sound.decode_file(path)
    assert decoded == (PCM_BE, sdl3.SDL_AUDIO_S16BE, 1, FREQ)
    assert decoded.data == PCM_BE
    assert sound.decode_file(str(path)) == decoded


def test_iostream_source_is_copied_and_left_open() -> None:
    stream = sdl3.IOStream.from_bytes(b"junk" + wav())
    stream.seek(4)
    sample = sound.Sample(stream, ext="wav")
    assert not stream.closed
    stream.seek(0)
    assert stream.read(4) == b"junk"
    stream.close()
    assert sample.decode_all() == PCM
    sample.close()


def test_iostream_errors() -> None:
    stream = sdl3.IOStream.from_bytes(wav())
    stream.read()
    with pytest.raises(ValueError, match="no audio data"):
        sound.Sample(stream)
    stream.close()
    with pytest.raises(ValueError, match="closed"):
        sound.Sample(stream)


def test_bytearray_is_copied() -> None:
    data = bytearray(wav())
    with sound.Sample.from_bytes(data) as sample:
        data[:] = bytes(len(data))
        assert sample.decode_all() == PCM


def test_errors(tmp_path: Path) -> None:
    with pytest.raises(sdl3.SdlError, match="unsupported"):
        sound.Sample.from_bytes(b"not audio at all" * 100)
    (tmp_path / "bad.wav").write_bytes(b"nope" * 100)
    with pytest.raises(sdl3.SdlError):
        sound.Sample(tmp_path / "bad.wav")
    with pytest.raises(sdl3.SdlError):
        sound.Sample(tmp_path / "missing.wav")
    with pytest.raises(sdl3.SdlError):
        sound.Sample.from_bytes(wav()[:20])
    with pytest.raises(ValueError, match="empty"):
        sound.Sample.from_bytes(b"")
    for size in (0, -1, 2**30 + 1):
        with pytest.raises(ValueError, match="buffer_size"):
            sound.Sample.from_bytes(wav(), buffer_size=size)
        with pytest.raises(ValueError, match="buffer_size"):
            sound.Sample(tmp_path / "bad.wav", buffer_size=size)
    with pytest.raises(TypeError):
        sound.Sample(12)
    with pytest.raises(TypeError):
        sound.Sample.from_bytes("text")
    with sound.Sample.from_bytes(wav()) as sample:
        for ms in (-1, 2**32):
            with pytest.raises(ValueError, match="ms must"):
                sample.seek(ms)
        with pytest.raises(sdl3.SdlError, match=r"\w"):
            sample.seek(10_000_000)


def test_truncated_data_ends_or_raises() -> None:
    with sound.Sample.from_bytes(wav()[:-1001]) as sample:
        try:
            data = sample.decode_all()
        except sdl3.SdlError:
            return
        assert PCM.startswith(data)


def assert_dead(sample: sound.Sample) -> None:
    assert sample.closed
    assert "closed" in repr(sample)
    for call in (
        sample.read,
        sample.decode_all,
        sample.rewind,
        lambda: sample.seek(0),
        lambda: next(sample),
        lambda: sample.freq,
        lambda: sample.eof,
    ):
        with pytest.raises(ValueError, match="closed"):
            call()


def test_use_after_close() -> None:
    sample = sound.Sample.from_bytes(wav())
    assert not sample.closed
    sample.close()
    sample.close()
    assert_dead(sample)


def test_use_after_quit() -> None:
    old = sound.Sample.from_bytes(wav())
    unused = sound.Sample.from_bytes(wav())
    sdl3.quit()
    new = sound.Sample.from_bytes(wav())  # Sound_Init() runs again
    assert_dead(old)
    old.close()
    del unused
    assert new.decode_all() == PCM


def test_quit_audio_subsystem_keeps_samples() -> None:
    with sound.Sample.from_bytes(wav()) as sample:
        sdl3.quit_subsystem(sdl3.INIT_AUDIO)
        assert sample.decode_all() == PCM


def test_feeds_audio_stream() -> None:
    with sound.Sample.from_bytes(wav(), buffer_size=1001) as sample:
        stream = sdl3.AudioStream(sample.freq, sample.format, sample.channels)
        for part in sample:
            stream.put_data(part)
        stream.close()


def run_threads(*targets: Callable[[], object]) -> None:
    failures = []

    def guard(target: Callable[[], object]) -> None:
        try:
            target()
        except ValueError as exc:
            if "closed" not in str(exc):
                failures.append(exc)
        except BaseException as exc:
            failures.append(exc)

    threads = [threading.Thread(target=guard, args=(t,)) for t in targets]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join(60)
        assert not thread.is_alive()
    assert not failures


@pytest.mark.parametrize(("data", "ext"), [(mp3(200), "mp3"), (mod(), "mod")], ids=["mp3", "mod"])
def test_threads_close_and_quit_during_decode(data: bytes, ext: str) -> None:
    for _ in range(5):
        samples = [sound.Sample.from_bytes(data, ext=ext, buffer_size=256) for _ in range(3)]
        started = threading.Barrier(5)

        def decode(
            sample: sound.Sample, started: threading.Barrier = started
        ) -> Callable[[], None]:
            def run() -> None:
                started.wait()
                sample.decode_all()

            return run

        def iterate(
            sample: sound.Sample = samples[1], started: threading.Barrier = started
        ) -> None:
            started.wait()
            for _part in sample:
                if sample.can_seek:
                    sample.seek(0)
                break
            sample.read()

        def closer(sample: sound.Sample = samples[0], started: threading.Barrier = started) -> None:
            started.wait()
            sample.close()

        def quitter(started: threading.Barrier = started) -> None:
            started.wait()
            sdl3.quit()

        run_threads(decode(samples[0]), decode(samples[2]), iterate, closer, quitter)
