import os
import shlex
import shutil
import subprocess
import sys
import sysconfig
from pathlib import Path

from setuptools import Extension, setup
from setuptools.command.build_ext import build_ext


class CMakeBuildExt(build_ext):
    def get_ext_fullpath(self, ext_name: str) -> str:
        if ext_name != "sdl3":
            return super().get_ext_fullpath(ext_name)
        # A regular extension named "sdl3" would be a top-level sdl3<EXT_SUFFIX>
        # module. We deliberately install it as the package initializer
        # sdl3/__init__<EXT_SUFFIX> instead, so no standalone C extension is
        # importable as a separate module.
        base = Path(super().get_ext_fullpath(ext_name))
        suffix = base.name[len("sdl3") :]
        return str(base.parent / "sdl3" / f"__init__{suffix}")

    def run(self) -> None:
        root = Path(__file__).resolve().parent
        build_dir = root / "build" / "cmake"
        build_temp = Path(self.build_temp).resolve()
        suffix = sysconfig.get_config_var("EXT_SUFFIX") or ".so"
        extra_cmake_args = shlex.split(os.environ.get("CMAKE_ARGS", ""), posix=os.name != "nt")
        if os.name == "nt" and "-A" not in extra_cmake_args:
            plat = sysconfig.get_platform()
            if plat == "win32":
                extra_cmake_args = ["-A", "Win32", *extra_cmake_args]
            elif plat == "win-arm64":
                extra_cmake_args = ["-A", "ARM64", *extra_cmake_args]

        cache_file = build_dir / "CMakeCache.txt"
        if cache_file.exists():
            cache_text = cache_file.read_text(encoding="utf-8", errors="ignore")
            if f"PYTHON_EXECUTABLE:UNINITIALIZED={sys.executable}" not in cache_text:
                shutil.rmtree(build_dir)

        subprocess.run(
            [
                "cmake",
                "-S",
                str(root),
                "-B",
                str(build_dir),
                "-DCMAKE_BUILD_TYPE=Release",
                f"-DPYTHON_INCLUDE_DIR={sysconfig.get_path('include')}",
                f"-DPYTHON_EXECUTABLE={sys.executable}",
                f"-DEXT_SUFFIX={suffix}",
                f"-DCMAKE_LIBRARY_OUTPUT_DIRECTORY={build_temp}",
                *extra_cmake_args,
            ],
            check=True,
        )
        # --config selects the Release configuration on multi-config
        # generators (Visual Studio); single-config generators ignore it.
        subprocess.run(
            [
                "cmake",
                "--build",
                str(build_dir),
                "--config",
                "Release",
                "-j",
                str(os.cpu_count() or 2),
            ],
            check=True,
        )

        dest = Path(self.get_ext_fullpath("sdl3"))
        dest.parent.mkdir(parents=True, exist_ok=True)
        # Remove any stale standalone extension from older builds so it cannot
        # remain importable as sdl3._sdl3.
        for legacy in dest.parent.glob("_sdl3*"):
            if legacy.is_file():
                legacy.unlink()
        shutil.copy2(build_temp / dest.name, dest)


setup(ext_modules=[Extension("sdl3", sources=[])], cmdclass={"build_ext": CMakeBuildExt})
