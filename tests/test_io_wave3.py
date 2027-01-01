from __future__ import annotations

import os
import sys
from pathlib import Path

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import filesystem, process, properties, storage


def test_properties_mapping_roundtrip() -> None:
    sdl3.init(0)
    try:
        with properties.Properties() as props:
            assert not props.is_closed
            assert len(props) == 0

            props["name"] = "py-sdl3"
            props["count"] = 42
            props["ratio"] = 2.5
            props["enabled"] = True

            assert len(props) == 4
            assert "name" in props
            assert "missing" not in props
            assert 123 not in props  # type: ignore[operator]

            assert props["name"] == "py-sdl3"
            assert props["count"] == 42
            assert props["ratio"] == pytest.approx(2.5)
            assert props["enabled"] is True

            assert props.prop_type("name") == properties.PropertyType.STRING
            assert props.prop_type("count") == properties.PropertyType.NUMBER
            assert props.prop_type("ratio") == properties.PropertyType.FLOAT
            assert props.prop_type("enabled") == properties.PropertyType.BOOLEAN
            assert props.prop_type("missing") == properties.PropertyType.INVALID

            assert set(props) == {"name", "count", "ratio", "enabled"}
            assert props.get_string("missing", "fallback") == "fallback"
            assert props.get_number("missing", 7) == 7
            assert props.get_float("missing", 1.25) == pytest.approx(1.25)
            assert props.get_bool("missing", True) is True

            del props["count"]
            assert "count" not in props
            assert len(props) == 3

            with pytest.raises(KeyError):
                _ = props["count"]
            with pytest.raises(KeyError):
                del props["count"]
            with pytest.raises(TypeError):
                props["bad"] = object()

            assert "Properties" in repr(props)

        assert props.is_closed
        props.close()  # idempotent
    finally:
        sdl3.quit()


def test_filesystem_operations(tmp_path: Path) -> None:
    sdl3.init(0)
    try:
        bp = filesystem.base_path()
        assert bp is None or isinstance(bp, Path)

        home = filesystem.user_folder(filesystem.Folder.HOME)
        assert home is None or isinstance(home, Path)

        subdir = tmp_path / "nested" / "dir"
        filesystem.create_dir(subdir)
        assert subdir.is_dir()

        src = subdir / "alpha.txt"
        src.write_bytes(b"hello sdl3")

        info = filesystem.stat(src)
        assert info.type == filesystem.PathType.FILE
        assert info.size == 10

        dir_info = filesystem.stat(subdir)
        assert dir_info.type == filesystem.PathType.DIRECTORY

        copied = subdir / "beta.txt"
        filesystem.copy_file(src, copied)
        assert copied.read_bytes() == b"hello sdl3"

        renamed = subdir / "gamma.txt"
        filesystem.rename(copied, renamed)
        assert not copied.exists()
        assert renamed.read_bytes() == b"hello sdl3"

        entries = set(filesystem.list_dir(subdir))
        assert entries == {"alpha.txt", "gamma.txt"}

        filesystem.remove(renamed)
        assert not renamed.exists()
        filesystem.remove(src)
        filesystem.remove(subdir)
        assert not subdir.exists()
    finally:
        sdl3.quit()


def test_storage_open_file_roundtrip(tmp_path: Path) -> None:
    sdl3.init(0)
    try:
        with storage.Storage.open_file(tmp_path) as st:
            assert not st.is_closed
            assert st.ready
            assert isinstance(st.space_remaining, int)

            st.mkdir("saves")
            payload = b"save-data-12345"
            st.write_file("saves/slot1.bin", payload)

            assert st.file_size("saves/slot1.bin") == len(payload)
            assert st.read_file("saves/slot1.bin") == payload

            st.write_file("saves/empty.bin", b"")
            assert st.file_size("saves/empty.bin") == 0
            assert st.read_file("saves/empty.bin") == b""

            st.remove("saves/empty.bin")
            st.remove("saves/slot1.bin")
            st.remove("saves")

            with pytest.raises(sdl3.SdlError):
                st.file_size("saves/slot1.bin")

        assert st.is_closed
        st.close()  # idempotent
    finally:
        sdl3.quit()


@pytest.mark.skipif(sys.platform == "emscripten", reason="Emscripten has no processes")
def test_process_echo_stdout() -> None:
    sdl3.init(0)
    try:
        with process.Process.create(
            [sys.executable, "-c", "import sys; sys.stdout.write('hello-sdl3')"],
            pipe_stdio=True,
        ) as proc:
            assert not proc.is_closed
            output = proc.read()
            assert output == b"hello-sdl3"
            exit_code = proc.wait(block=True)
            assert exit_code == 0
            assert "Process" in repr(proc)

        assert proc.is_closed
        proc.close()  # idempotent
    finally:
        sdl3.quit()
