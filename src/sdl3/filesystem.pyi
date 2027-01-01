from __future__ import annotations

import os
from dataclasses import dataclass
from enum import IntEnum
from pathlib import Path

class Folder(IntEnum):
    HOME = 0
    DESKTOP = 1
    DOCUMENTS = 2
    DOWNLOADS = 3
    MUSIC = 4
    PICTURES = 5
    PUBLICSHARE = 6
    SAVEDGAMES = 7
    SCREENSHOTS = 8
    TEMPLATES = 9
    VIDEOS = 10
    COUNT = 11

class PathType(IntEnum):
    NONE = 0
    FILE = 1
    DIRECTORY = 2
    OTHER = 3

@dataclass(frozen=True)
class PathInfo:
    type: PathType
    size: int
    create_time: int
    modify_time: int
    access_time: int

def base_path() -> Path | None: ...
def pref_path(org: str, app: str) -> Path: ...
def user_folder(folder: Folder | int) -> Path | None: ...
def copy_file(src: os.PathLike[str] | str, dst: os.PathLike[str] | str) -> None: ...
def remove(path: os.PathLike[str] | str) -> None: ...
def rename(old: os.PathLike[str] | str, new: os.PathLike[str] | str) -> None: ...
def create_dir(path: os.PathLike[str] | str) -> None: ...
def list_dir(path: os.PathLike[str] | str) -> list[str]: ...
def stat(path: os.PathLike[str] | str) -> PathInfo: ...
