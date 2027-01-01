from __future__ import annotations

import os
import sys

import pytest

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import sdl3
from sdl3 import blendmode, camera, gl, metal, rect, vulkan


def test_rect_geometry_math() -> None:
    p = rect.Point(3, 4)
    fp = rect.FPoint(1.5, 2.5)
    assert p.as_tuple() == (3, 4)
    assert fp.as_tuple() == (1.5, 2.5)

    r1 = rect.Rect(0, 0, 10, 10)
    r2 = rect.Rect(5, 5, 10, 10)
    r3 = rect.Rect(20, 20, 5, 5)
    assert r1.center == rect.FPoint(5.0, 5.0)
    assert r1.as_tuple() == (0, 0, 10, 10)
    assert r1.contains(rect.Point(0, 0))
    assert r1.contains(rect.Point(9, 9))
    assert not r1.contains(rect.Point(10, 10))
    assert r1.intersects(r2)
    assert not r1.intersects(r3)
    assert r1.intersection(r2) == rect.Rect(5, 5, 5, 5)
    assert r1.intersection(r3) is None
    assert r1.union(r2) == rect.Rect(0, 0, 15, 15)

    fr1 = rect.FRect(0.0, 0.0, 10.0, 10.0)
    fr2 = rect.FRect(5.0, 5.0, 10.0, 10.0)
    assert fr1.center == rect.FPoint(5.0, 5.0)
    assert fr1.as_tuple() == (0.0, 0.0, 10.0, 10.0)
    assert fr1.contains(rect.FPoint(2.5, 7.5))
    assert fr1.intersects(fr2)
    assert fr1.intersection(fr2) == rect.FRect(5.0, 5.0, 5.0, 5.0)
    assert fr1.union(fr2) == rect.FRect(0.0, 0.0, 15.0, 15.0)


def test_blendmode_enums_and_compose() -> None:
    assert blendmode.BlendMode.NONE == 0
    assert blendmode.BlendMode.BLEND != 0
    assert blendmode.BlendMode.INVALID == 0x7FFFFFFF
    assert blendmode.BlendOperation.ADD == 1
    assert blendmode.BlendFactor.ZERO == 1
    assert blendmode.BlendFactor.ONE == 2
    mode = blendmode.compose(
        blendmode.BlendFactor.SRC_ALPHA,
        blendmode.BlendFactor.ONE_MINUS_SRC_ALPHA,
        blendmode.BlendOperation.ADD,
        blendmode.BlendFactor.ONE,
        blendmode.BlendFactor.ONE_MINUS_SRC_ALPHA,
        blendmode.BlendOperation.ADD,
    )
    assert isinstance(mode, int)
    assert mode != blendmode.BlendMode.INVALID


def test_camera_get_ids_and_invalid_id() -> None:
    sdl3.init(sdl3.INIT_CAMERA)
    try:
        assert camera.CameraPosition.UNKNOWN == 0
        assert camera.CameraPosition.FRONT_FACING == 1
        assert camera.CameraPosition.BACK_FACING == 2
        ids = camera.get_ids()
        assert isinstance(ids, list)
        assert all(isinstance(i, int) for i in ids)
        infos = camera.list_cameras()
        assert len(infos) == len(ids)
        with pytest.raises(sdl3.SdlError):
            camera.Camera(999999)
    finally:
        sdl3.quit()


def test_vulkan_graceful_no_icd() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        try:
            vulkan.load_library()
        except sdl3.SdlError:
            return
        try:
            exts = vulkan.get_instance_extensions()
            assert isinstance(exts, list)
            assert all(isinstance(e, str) for e in exts)
        except sdl3.SdlError:
            pass
        finally:
            vulkan.unload_library()
    finally:
        sdl3.quit()


def test_metal_is_supported() -> None:
    supported = metal.is_supported()
    assert isinstance(supported, bool)
    assert supported == (sys.platform == "darwin")


def test_gl_attributes_get_set_reset() -> None:
    sdl3.init(sdl3.INIT_VIDEO)
    try:
        gl.reset_attributes()
        gl.set_attribute(gl.GLAttr.RED_SIZE, 8)
        try:
            assert gl.get_attribute(gl.GLAttr.RED_SIZE) == 8
        except sdl3.SdlError as exc:
            if "No dynamic GL support" in str(exc) or "dummy" in str(exc):
                pytest.skip(f"GL unavailable under headless driver: {exc}")
            raise
        gl.set_attribute(gl.GLAttr.CONTEXT_MAJOR_VERSION, 3)
        gl.set_attribute(gl.GLAttr.CONTEXT_MINOR_VERSION, 3)
        assert gl.get_attribute(gl.GLAttr.CONTEXT_MAJOR_VERSION) == 3
        assert gl.get_attribute(gl.GLAttr.CONTEXT_MINOR_VERSION) == 3
        gl.reset_attributes()
    finally:
        sdl3.quit()
