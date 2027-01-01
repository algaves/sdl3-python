"""Pythonic bindings for SDL3 filesystem utilities (SDL_filesystem.h)."""

from __future__ import annotations

import os
from dataclasses import dataclass
from enum import IntEnum
from pathlib import Path
from typing import TYPE_CHECKING, Union

from . import (
    FOLDER_COUNT,
    FOLDER_DESKTOP,
    FOLDER_DOCUMENTS,
    FOLDER_DOWNLOADS,
    FOLDER_HOME,
    FOLDER_MUSIC,
    FOLDER_PICTURES,
    FOLDER_PUBLICSHARE,
    FOLDER_SAVEDGAMES,
    FOLDER_SCREENSHOTS,
    FOLDER_TEMPLATES,
    FOLDER_VIDEOS,
    PATHTYPE_DIRECTORY,
    PATHTYPE_FILE,
    PATHTYPE_NONE,
    PATHTYPE_OTHER,
    fs_base_path,
    fs_copy_file,
    fs_create_dir,
    fs_list_dir,
    fs_pref_path,
    fs_remove,
    fs_rename,
    fs_stat,
    fs_user_folder,
)

if TYPE_CHECKING:
    PathLikeStr = Union[os.PathLike[str], str]


class Folder(IntEnum):
    """Standard OS-provided user folders exposed by SDL3."""

    HOME = FOLDER_HOME
    DESKTOP = FOLDER_DESKTOP
    DOCUMENTS = FOLDER_DOCUMENTS
    DOWNLOADS = FOLDER_DOWNLOADS
    MUSIC = FOLDER_MUSIC
    PICTURES = FOLDER_PICTURES
    PUBLICSHARE = FOLDER_PUBLICSHARE
    SAVEDGAMES = FOLDER_SAVEDGAMES
    SCREENSHOTS = FOLDER_SCREENSHOTS
    TEMPLATES = FOLDER_TEMPLATES
    VIDEOS = FOLDER_VIDEOS
    COUNT = FOLDER_COUNT


class PathType(IntEnum):
    """Filesystem entry types reported by SDL3."""

    NONE = PATHTYPE_NONE
    FILE = PATHTYPE_FILE
    DIRECTORY = PATHTYPE_DIRECTORY
    OTHER = PATHTYPE_OTHER


@dataclass(frozen=True)
class PathInfo:
    """Metadata for a filesystem path."""

    type: PathType
    size: int
    create_time: int
    modify_time: int
    access_time: int


def base_path() -> Path | None:
    """Return the directory where the application was run from, or None."""
    result = fs_base_path()
    return Path(result) if result is not None else None


def pref_path(org: str, app: str) -> Path:
    """Return the user-and-app-specific writable directory."""
    return Path(fs_pref_path(org, app))


def user_folder(folder: Folder | int) -> Path | None:
    """Return the path for a standard OS user folder, or None."""
    result = fs_user_folder(int(folder))
    return Path(result) if result is not None else None


def copy_file(src: PathLikeStr, dst: PathLikeStr) -> None:
    """Copy a file from ``src`` to ``dst``."""
    fs_copy_file(os.fspath(src), os.fspath(dst))


def remove(path: PathLikeStr) -> None:
    """Remove a file or an empty directory."""
    fs_remove(os.fspath(path))


def rename(old: PathLikeStr, new: PathLikeStr) -> None:
    """Rename or move a file or directory."""
    fs_rename(os.fspath(old), os.fspath(new))


def create_dir(path: PathLikeStr) -> None:
    """Create a directory and any missing parent directories."""
    fs_create_dir(os.fspath(path))


def list_dir(path: PathLikeStr) -> list[str]:
    """Return the entry names contained in ``path``."""
    return list(fs_list_dir(os.fspath(path)))


def stat(path: PathLikeStr) -> PathInfo:
    """Return metadata for ``path``."""
    ptype, size, create_time, modify_time, access_time = fs_stat(os.fspath(path))
    return PathInfo(
        type=PathType(ptype),
        size=size,
        create_time=create_time,
        modify_time=modify_time,
        access_time=access_time,
    )


__all__: list[str] = [
    "Folder",
    "PathInfo",
    "PathType",
    "base_path",
    "copy_file",
    "create_dir",
    "list_dir",
    "pref_path",
    "remove",
    "rename",
    "stat",
    "user_folder",
]
