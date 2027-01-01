"""Pythonic wrapper for SDL3's SDL_App* main-callback lifecycle API."""

from __future__ import annotations

import sys
from enum import IntEnum
from typing import TYPE_CHECKING, Callable, Sequence

from . import APP_CONTINUE, APP_FAILURE, APP_SUCCESS, app_run


class AppResult(IntEnum):
    """Return status for SDL_App* callbacks."""

    CONTINUE = APP_CONTINUE
    SUCCESS = APP_SUCCESS
    FAILURE = APP_FAILURE


if TYPE_CHECKING:
    from . import Event

    InitCallback = Callable[[list[str]], AppResult]
    IterateCallback = Callable[[], AppResult]
    EventCallback = Callable[[Event], AppResult]
    QuitCallback = Callable[[AppResult], None]


def run(
    init: InitCallback | None = None,
    iterate: IterateCallback | None = None,
    event: EventCallback | None = None,
    quit: QuitCallback | None = None,
    argv: Sequence[str] | None = None,
) -> AppResult:
    """Run an SDL3 main-callback application via ``SDL_EnterAppMainCallbacks``."""
    args = list(sys.argv) if argv is None else list(argv)

    def _quit_wrapper(raw_result: int) -> None:
        if quit is not None:
            quit(AppResult(raw_result))

    rc = app_run(
        init=init,
        iterate=iterate,
        event=event,
        quit=_quit_wrapper if quit is not None else None,
        argv=args,
    )
    return AppResult(rc)


class App:
    """Base class for SDL3 main-callback applications."""

    def on_init(self, argv: list[str]) -> AppResult:  # noqa: ARG002
        return AppResult.CONTINUE

    def on_iterate(self) -> AppResult:
        return AppResult.SUCCESS

    def on_event(self, event: Event) -> AppResult:  # noqa: ARG002
        return AppResult.CONTINUE

    def on_quit(self, result: AppResult) -> None:
        pass

    def run(self, argv: Sequence[str] | None = None) -> AppResult:
        return run(
            init=self.on_init,
            iterate=self.on_iterate,
            event=self.on_event,
            quit=self.on_quit,
            argv=argv,
        )


__all__: list[str] = [
    "App",
    "AppResult",
    "run",
]
