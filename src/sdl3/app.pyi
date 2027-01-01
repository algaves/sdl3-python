from __future__ import annotations

from collections.abc import Callable, Sequence
from enum import IntEnum

from . import Event

class AppResult(IntEnum):
    CONTINUE = 0
    SUCCESS = 1
    FAILURE = 2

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
) -> AppResult: ...

class App:
    def on_init(self, argv: list[str]) -> AppResult: ...
    def on_iterate(self) -> AppResult: ...
    def on_event(self, event: Event) -> AppResult: ...
    def on_quit(self, result: AppResult) -> None: ...
    def run(self, argv: Sequence[str] | None = None) -> AppResult: ...
