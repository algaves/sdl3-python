import os
import shutil
import subprocess
import sys
import sysconfig
from pathlib import Path

from setuptools import Extension, setup
from setuptools.command.build_ext import build_ext


class CMakeBuildExt(build_ext):
    def run(self) -> None:
        root = Path(__file__).resolve().parent
        build_dir = root / "build" / "cmake"
        build_temp = Path(self.build_temp).resolve()
        suffix = sysconfig.get_config_var("EXT_SUFFIX") or ".so"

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

        dest = Path(self.get_ext_fullpath("sdl3._sdl3"))
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(build_temp / dest.name, dest)


setup(ext_modules=[Extension("sdl3._sdl3", sources=[])], cmdclass={"build_ext": CMakeBuildExt})
