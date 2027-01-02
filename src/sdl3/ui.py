"""Pythonic bindings for SDL3 UI helpers (message boxes, file dialogs, system tray)."""

from __future__ import annotations

import asyncio
import os
import re
from enum import IntEnum
from pathlib import Path
from typing import TYPE_CHECKING, Callable, Iterable, List, NamedTuple, Optional, Tuple

from . import (
    DIALOG_OPEN_FILE,
    DIALOG_OPEN_FOLDER,
    DIALOG_SAVE_FILE,
    INIT_VIDEO,
    MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT,
    MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT,
    MESSAGEBOX_ERROR,
    MESSAGEBOX_INFORMATION,
    MESSAGEBOX_WARNING,
    TRAYENTRY_BUTTON,
    TRAYENTRY_CHECKBOX,
    TRAYENTRY_SUBMENU,
    NativeTray,
    SdlError,
    SdlMemoryError,
    ui_message_box,
    ui_poll_dialogs,
    ui_show_dialog,
    ui_tray_supported,
    was_init,
)

if TYPE_CHECKING:
    from types import TracebackType

    from . import Surface, Window

DialogCallback = Callable[[Optional[List[Path]], int], object]
DialogFilter = Tuple[str, str]
ClickCallback = Callable[[], object]

# SDL only accepts these, and reads out of bounds on an empty pattern.
_PATTERN = re.compile(r"\*|[A-Za-z0-9_.-]+(;[A-Za-z0-9_.-]+)*")
_POLL_INTERVAL = 0.01


class MessageBoxFlag(IntEnum):
    """Flags controlling the appearance and button layout of SDL3 message boxes."""

    ERROR = MESSAGEBOX_ERROR
    WARNING = MESSAGEBOX_WARNING
    INFORMATION = MESSAGEBOX_INFORMATION
    BUTTONS_LEFT_TO_RIGHT = MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT
    BUTTONS_RIGHT_TO_LEFT = MESSAGEBOX_BUTTONS_RIGHT_TO_LEFT


def message_box(
    flags: MessageBoxFlag | int,
    title: str,
    message: str,
    window: Window | None = None,
) -> None:
    """Display a simple modal message box."""
    ui_message_box(int(flags), title, message, window)


class DialogResult(NamedTuple):
    """Outcome of an awaited file dialog: ``paths`` is empty if it was cancelled."""

    paths: list[Path]
    filter_index: int


def _show_dialog(
    kind: int,
    callback: Callable[[list[str] | None, int, str | None], object],
    *,
    window: Window | None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
    polled: bool = False,
) -> None:
    pairs = [(name, pattern) for name, pattern in filters or ()]
    for _name, pattern in pairs:
        if not _PATTERN.fullmatch(pattern):
            raise ValueError(
                f"Invalid file filter pattern {pattern!r}: expected '*' or extensions "
                "separated by semicolons, such as 'png;jpg'"
            )
    location = None if default_location is None else os.fsdecode(default_location)
    ui_show_dialog(kind, callback, window, tuple(pairs), location, allow_many, polled)


def _show_with_callback(
    kind: int,
    callback: DialogCallback,
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> None:
    if not callable(callback):
        raise TypeError("callback must be callable")

    def done(paths: list[str] | None, filter_index: int, _error: str | None) -> None:
        callback(None if paths is None else [Path(path) for path in paths], filter_index)

    _show_dialog(
        kind,
        done,
        window=window,
        filters=filters,
        default_location=default_location,
        allow_many=allow_many,
    )


async def _show_and_wait(
    kind: int,
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> DialogResult:
    results: list[tuple[list[str] | None, int, str | None]] = []

    def done(paths: list[str] | None, filter_index: int, error: str | None) -> None:
        results.append((paths, filter_index, error))

    _show_dialog(
        kind,
        done,
        window=window,
        filters=filters,
        default_location=default_location,
        allow_many=allow_many,
        polled=True,
    )
    while True:
        ui_poll_dialogs()
        if results:
            break
        if not was_init(INIT_VIDEO):
            # The result of some dialogs arrives through what quit() shut down.
            raise SdlError("SDL was shut down while the file dialog was open")
        await asyncio.sleep(_POLL_INTERVAL)
    paths, filter_index, error = results[0]
    if paths is None:
        raise (SdlMemoryError if error == "Out of memory" else SdlError)(error)
    return DialogResult([Path(path) for path in paths], filter_index)


def open_file_dialog(
    callback: DialogCallback,
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> None:
    """Show a dialog for choosing one or more existing files.

    ``callback(paths, filter_index)`` runs later, in the thread that processes
    events (``poll_event``, ``poll_events``, ``wait_event``, ``pump_events`` or
    ``app.run``), even if the dialog could not be shown:

    * ``paths`` is a list of :class:`pathlib.Path`, empty if the user cancelled.
    * ``paths`` is ``None`` if the dialog failed. The event function that ran the
      callback then raises :class:`sdl3.SdlError`.
    * ``filter_index`` is the chosen filter, or -1 if unknown (always on Linux).

    ``filters`` holds ``(label, pattern)`` pairs, where a pattern is ``"*"`` or a
    list of extensions such as ``"png;jpg"``. Call this from the main thread after
    ``init()``. Do not close ``window`` before the callback has run.
    """
    _show_with_callback(
        DIALOG_OPEN_FILE,
        callback,
        window=window,
        filters=filters,
        default_location=default_location,
        allow_many=allow_many,
    )


def save_file_dialog(
    callback: DialogCallback,
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
) -> None:
    """Show a dialog for choosing where to save a file. See :func:`open_file_dialog`.

    The chosen file may already exist.
    """
    _show_with_callback(
        DIALOG_SAVE_FILE,
        callback,
        window=window,
        filters=filters,
        default_location=default_location,
    )


def open_folder_dialog(
    callback: DialogCallback,
    *,
    window: Window | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> None:
    """Show a dialog for choosing one or more folders. See :func:`open_file_dialog`."""
    _show_with_callback(
        DIALOG_OPEN_FOLDER,
        callback,
        window=window,
        default_location=default_location,
        allow_many=allow_many,
    )


async def open_file_dialog_async(
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> DialogResult:
    """Show an open file dialog and wait for its :class:`DialogResult`.

    Pumps events while waiting, without removing any from the queue. Raises
    :class:`sdl3.SdlError` if the dialog fails or SDL is shut down meanwhile.
    Cancelling the task does not close the dialog, but discards its result.
    """
    return await _show_and_wait(
        DIALOG_OPEN_FILE,
        window=window,
        filters=filters,
        default_location=default_location,
        allow_many=allow_many,
    )


async def save_file_dialog_async(
    *,
    window: Window | None = None,
    filters: Iterable[DialogFilter] | None = None,
    default_location: str | os.PathLike[str] | None = None,
) -> DialogResult:
    """Awaitable :func:`save_file_dialog`; see :func:`open_file_dialog_async`."""
    return await _show_and_wait(
        DIALOG_SAVE_FILE, window=window, filters=filters, default_location=default_location
    )


async def open_folder_dialog_async(
    *,
    window: Window | None = None,
    default_location: str | os.PathLike[str] | None = None,
    allow_many: bool = False,
) -> DialogResult:
    """Awaitable :func:`open_folder_dialog`; see :func:`open_file_dialog_async`."""
    return await _show_and_wait(
        DIALOG_OPEN_FOLDER, window=window, default_location=default_location, allow_many=allow_many
    )


def tray_supported() -> bool:
    """Return True if this platform and video driver can have system trays.

    Creating a :class:`Tray` may still fail, for example if the desktop libraries
    it needs are not installed.
    """
    return ui_tray_supported()


class TrayEntry:
    """Entry of a :class:`TrayMenu`; created by its ``add_*`` methods."""

    def __init__(self, menu: TrayMenu, entry_id: int, kind: int, separator: bool) -> None:
        self._menu = menu
        self._native = menu._native
        self._id = entry_id
        self._kind = kind
        self._separator = separator
        self._submenu: TrayMenu | None = None

    @property
    def menu(self) -> TrayMenu:
        """Menu this entry is in."""
        return self._menu

    @property
    def submenu(self) -> TrayMenu | None:
        """Menu this entry opens, if it was created by ``add_submenu()``."""
        return self._submenu

    @property
    def label(self) -> str | None:
        """Text of the entry, or None for a separator."""
        label: str | None = self._native.get(self._id)[0]
        return label

    @label.setter
    def label(self, value: str) -> None:
        if self._separator:
            raise ValueError("A separator has no label")
        self._native.set_label(self._id, value)

    @property
    def checked(self) -> bool:
        """Whether a checkbox is checked; only checkboxes can be changed."""
        checked: bool = self._native.get(self._id)[1]
        return checked

    @checked.setter
    def checked(self, value: bool) -> None:
        if self._kind != TRAYENTRY_CHECKBOX:
            raise ValueError("Only checkbox entries can be checked")
        self._native.set_checked(self._id, value)

    @property
    def enabled(self) -> bool:
        """Whether the entry can be clicked. On macOS SDL only changes checkboxes."""
        enabled: bool = self._native.get(self._id)[2]
        return enabled

    @enabled.setter
    def enabled(self, value: bool) -> None:
        self._native.set_enabled(self._id, value)

    @property
    def on_click(self) -> ClickCallback | None:
        """Function called without arguments when the entry is clicked, or None."""
        callback: ClickCallback | None = self._native.get(self._id)[3]
        return callback

    @on_click.setter
    def on_click(self, value: ClickCallback | None) -> None:
        if value is not None and (self._separator or self._submenu is not None):
            raise ValueError("Only buttons and checkboxes can be clicked")
        self._native.set_callback(self._id, _check_callback(value))

    def click(self) -> None:
        """Simulate a click. A checkbox changes now; ``on_click`` runs with the next events."""
        self._native.click(self._id)

    def remove(self) -> None:
        """Remove the entry, with its submenu. Neither can be used afterwards."""
        self._native.remove(self._id)
        self._menu._entries.remove(self)

    def __repr__(self) -> str:
        try:
            label = self.label
        except (ValueError, RuntimeError):
            return "<TrayEntry (unavailable)>"
        return "<TrayEntry separator>" if label is None else f"<TrayEntry label={label!r}>"


class TrayMenu:
    """Menu of a :class:`Tray` or of one of its entries."""

    def __init__(self, native: NativeTray, menu_id: int, entry: TrayEntry | None) -> None:
        self._native = native
        self._id = menu_id
        self._entry = entry
        self._entries: list[TrayEntry] = []

    @property
    def entry(self) -> TrayEntry | None:
        """Entry that opens this submenu, or None for the menu of the tray."""
        return self._entry

    @property
    def entries(self) -> tuple[TrayEntry, ...]:
        """Entries in display order; empty once the tray is closed."""
        return () if self._native.closed else tuple(self._entries)

    def _insert(
        self,
        kind: int,
        label: str | None,
        *,
        index: int | None,
        enabled: bool = True,
        checked: bool = False,
        on_click: ClickCallback | None = None,
    ) -> TrayEntry:
        count = len(self._entries)
        position = count if index is None else index
        if not 0 <= position <= count:
            raise IndexError(f"index must be between 0 and {count}")
        entry_id = self._native.insert(
            self._id, position, kind, label, enabled, checked, _check_callback(on_click)
        )
        entry = TrayEntry(self, entry_id, kind, label is None)
        self._entries.insert(position, entry)
        return entry

    def add_button(
        self,
        label: str,
        on_click: ClickCallback | None = None,
        *,
        enabled: bool = True,
        index: int | None = None,
    ) -> TrayEntry:
        """Add a button, at the end or before position ``index``."""
        return self._insert(
            TRAYENTRY_BUTTON, _check_label(label), index=index, enabled=enabled, on_click=on_click
        )

    def add_checkbox(
        self,
        label: str,
        checked: bool = False,
        on_click: ClickCallback | None = None,
        *,
        enabled: bool = True,
        index: int | None = None,
    ) -> TrayEntry:
        """Add a checkbox, which changes before ``on_click`` runs."""
        return self._insert(
            TRAYENTRY_CHECKBOX,
            _check_label(label),
            index=index,
            enabled=enabled,
            checked=checked,
            on_click=on_click,
        )

    def add_separator(self, *, index: int | None = None) -> TrayEntry:
        """Add a separator line."""
        return self._insert(TRAYENTRY_BUTTON, None, index=index)

    def add_submenu(
        self, label: str, *, enabled: bool = True, index: int | None = None
    ) -> TrayMenu:
        """Add an entry that opens a menu, and return that menu."""
        entry = self._insert(TRAYENTRY_SUBMENU, _check_label(label), index=index, enabled=enabled)
        entry._submenu = TrayMenu(self._native, entry._id, entry)
        return entry._submenu

    def __repr__(self) -> str:
        return f"<TrayMenu entries={len(self.entries)}>"


class Tray:
    """Icon in the system tray (notification area), with an optional menu.

    Use it from the main thread, after ``init()``; the menu works while events are
    processed. Click callbacks run in the event functions, never inside the click
    itself. The tray exists until :meth:`close`, the end of its ``with`` block,
    ``quit()``, or until neither it nor any of its menus and entries is referenced.

    Closing the last tray while no window is shown queues ``EVENT_QUIT``, as
    closing the last window does.
    """

    def __init__(self, icon: Surface | None = None, tooltip: str | None = None) -> None:
        self._native = NativeTray(icon, tooltip or "")
        self._icon = icon
        self._tooltip = tooltip
        self._menu: TrayMenu | None = None

    @property
    def icon(self) -> Surface | None:
        """Surface last set as the icon; SDL copied it. None for the default icon."""
        return self._icon

    @icon.setter
    def icon(self, value: Surface | None) -> None:
        self._native.set_icon(value)
        self._icon = value

    @property
    def tooltip(self) -> str | None:
        """Text shown when hovering over the icon, where supported (not on Linux)."""
        return self._tooltip

    @tooltip.setter
    def tooltip(self, value: str | None) -> None:
        self._native.set_tooltip(value or "")
        self._tooltip = value

    @property
    def menu(self) -> TrayMenu | None:
        """Menu made by :meth:`create_menu`, or None."""
        return self._menu

    @property
    def closed(self) -> bool:
        """Whether the tray has been closed, by :meth:`close` or ``quit()``."""
        closed: bool = self._native.closed
        return closed

    def create_menu(self) -> TrayMenu:
        """Create the menu of the tray. A tray has at most one."""
        self._native.create_menu()
        self._menu = TrayMenu(self._native, 0, None)
        return self._menu

    def close(self) -> None:
        """Remove the tray with its menus and callbacks. Does nothing if closed."""
        self._native.close()

    def __enter__(self) -> Tray:
        return self

    def __exit__(
        self,
        exc_type: type[BaseException] | None,
        exc_val: BaseException | None,
        exc_tb: TracebackType | None,
    ) -> None:
        self.close()

    def __repr__(self) -> str:
        return f"<Tray ({'closed' if self.closed else 'open'})>"


def _check_callback(callback: ClickCallback | None) -> ClickCallback | None:
    if callback is not None and not callable(callback):
        raise TypeError("on_click must be callable or None")
    return callback


def _check_label(label: str) -> str:
    if not isinstance(label, str):
        raise TypeError("label must be a str")
    return label


__all__: list[str] = [
    "ClickCallback",
    "DialogCallback",
    "DialogFilter",
    "DialogResult",
    "MessageBoxFlag",
    "Tray",
    "TrayEntry",
    "TrayMenu",
    "message_box",
    "open_file_dialog",
    "open_file_dialog_async",
    "open_folder_dialog",
    "open_folder_dialog_async",
    "save_file_dialog",
    "save_file_dialog_async",
    "tray_supported",
]
