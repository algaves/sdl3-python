"""GPU basics: list SDL_gpu drivers, create a Device, claim a Window.

Prints available GPU backends and shader-format support, claims a window for
the GPU device, and queries its swapchain texture format. Exits immediately;
if no GPU backend can be initialized, prints a clear message.
"""

from __future__ import annotations

import sdl3

try:
    from sdl3 import gpu as sdl_gpu
except ImportError as exc:
    print(f"sdl3.gpu is not available in this build: {exc}")
    raise SystemExit(0) from exc


def main() -> None:
    drivers = [sdl_gpu.get_driver(i) for i in range(sdl_gpu.get_num_drivers())]
    print(f"GPU drivers ({len(drivers)}): {', '.join(drivers) or '(none)'}")
    print(f"SPIR-V support: {sdl_gpu.supports_shader_formats(sdl_gpu.GPU_SHADERFORMAT_SPIRV)}")

    sdl3.init()
    try:
        try:
            with sdl_gpu.Device() as device:
                print(f"GPU device driver: {device.driver}")
                window = sdl3.Window("sdl3-python GPU device", 640, 480, sdl3.WINDOW_HIDDEN)
                try:
                    device.claim_window(window)
                    try:
                        fmt = device.swapchain_format(window)
                        print(f"window swapchain texture format: {fmt}")
                    finally:
                        device.release_window(window)
                finally:
                    window.close()
        except sdl3.SdlError as exc:
            print(f"no usable GPU device available: {exc}")
    finally:
        sdl3.quit()


if __name__ == "__main__":
    main()
