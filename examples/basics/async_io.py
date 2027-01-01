"""Asynchronous file loading with ``sdl3.asyncio``."""

from __future__ import annotations

import asyncio
from pathlib import Path

import sdl3

ASSET = Path(__file__).resolve().parents[1] / "assets" / "audio" / "tone.wav"


async def main() -> None:
    sdl3.init(0)
    try:
        # High-level helper using automatic reaper mode.
        data = await sdl3.asyncio.load_file(ASSET)
        print(f"Loaded {len(data)} bytes asynchronously from {ASSET.name}")
    finally:
        sdl3.quit()


if __name__ == "__main__":
    asyncio.run(main())
