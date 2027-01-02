from __future__ import annotations

import os
from enum import IntEnum
from pathlib import Path
from types import TracebackType
from typing import Callable, Iterable, NamedTuple

from . import Surface, Window

DialogCallback = Callable[[list[Path] | None, int], object]
DialogFilter = tuple[str, str]
ClickCallback = Callable[[], object]

class MessageBoxFlag(IntEnum):
    ERROR = 0x10
    WARNING = 0x20
    INFORMATION = 0x40
    BUTTONS_LEFT_TO_RIGHT = 0x80
    BUTTONS_RIGHT_TO_LEFT = 0x100

def message_box(
    flags: MessageBoxFlag | int,
    title: str,
    message: str,
    window: Window | None = None,
) -> None: ...

class DialogResult(NamedTuple):
    paths: list[Path]
    filter_index: int

def open_file_dialog(
    callback: DialogCallback,
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> None: ...
def save_file_dialog(
    callback: DialogCallback,
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
) -> None: ...
def open_folder_dialog(
    callback: DialogCallback,
    *,
    window: Window | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> None: ...
async def open_file_dialog_async(
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> DialogResult: ...
async def save_file_dialog_async(
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
) -> DialogResult: ...
async def open_folder_dialog_async(
    *,
    window: Window | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> DialogResult: ...
def tray_supported() -> bool: ...

class TrayEntry:
    label: str | None
    checked: bool
    enabled: bool
    on_click: ClickCallback | None
    @property
    def menu(self) -> TrayMenu: ...
    @property
    def submenu(self) -> TrayMenu | None: ...
    def click(self) -> None: ...
    def remove(self) -> None: ...

class TrayMenu:
    @property
    def entry(self) -> TrayEntry | None: ...
    @property
    def entries(self) -> tuple[TrayEntry, ...]: ...
    def add_button(
        self,
        label: str,
        on_click: ClickCallback | None = None,
        *,
        enabled: bool = True,
        index: int | None = None,
    ) -> TrayEntry: ...
    def add_checkbox(
        self,
        label: str,
        checked: bool = False,
        on_click: ClickCallback | None = None,
        *,
        enabled: bool = True,
        index: int | None = None,
    ) -> TrayEntry: ...
    def add_separator(self, *, index: int | None = None) -> TrayEntry: ...
    def add_submenu(
        self, label: str, *, enabled: bool = True, index: int | None = None
    ) -> TrayMenu: ...

class Tray:
    icon: Surface | None
    tooltip: str | None
    def __init__(self, icon: Surface | None = None, tooltip: str | None = None) -> None: ...
    @property
    def menu(self) -> TrayMenu | None: ...
    @property
    def closed(self) -> bool: ...
    def create_menu(self) -> TrayMenu: ...
    def close(self) -> None: ...
    def __enter__(self) -> Tray: ...
    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None: ...
