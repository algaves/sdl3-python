"""Pythonic bindings for SDL3 system utilities (clipboard, hints, log, power, locale, CPU, URL)."""

from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum

from . import (
    HINT_DEFAULT,
    HINT_NORMAL,
    HINT_OVERRIDE,
    LOG_CATEGORY_APPLICATION,
    LOG_CATEGORY_ASSERT,
    LOG_CATEGORY_AUDIO,
    LOG_CATEGORY_CUSTOM,
    LOG_CATEGORY_ERROR,
    LOG_CATEGORY_INPUT,
    LOG_CATEGORY_RENDER,
    LOG_CATEGORY_SYSTEM,
    LOG_CATEGORY_TEST,
    LOG_CATEGORY_VIDEO,
    LOG_PRIORITY_COUNT,
    LOG_PRIORITY_CRITICAL,
    LOG_PRIORITY_DEBUG,
    LOG_PRIORITY_ERROR,
    LOG_PRIORITY_INFO,
    LOG_PRIORITY_INVALID,
    LOG_PRIORITY_TRACE,
    LOG_PRIORITY_VERBOSE,
    LOG_PRIORITY_WARN,
    POWERSTATE_CHARGED,
    POWERSTATE_CHARGING,
    POWERSTATE_ERROR,
    POWERSTATE_NO_BATTERY,
    POWERSTATE_ON_BATTERY,
    POWERSTATE_UNKNOWN,
    sys_clipboard_clear,
    sys_clipboard_get_text,
    sys_clipboard_has_text,
    sys_clipboard_set_text,
    sys_cpu_info,
    sys_get_hint,
    sys_get_log_priority,
    sys_locales,
    sys_log,
    sys_open_url,
    sys_power_info,
    sys_reset_hint,
    sys_reset_log_priorities,
    sys_set_hint,
    sys_set_log_priority,
)


class HintPriority(IntEnum):
    """Priority levels for SDL3 configuration hints."""

    DEFAULT = HINT_DEFAULT
    NORMAL = HINT_NORMAL
    OVERRIDE = HINT_OVERRIDE


class LogPriority(IntEnum):
    """Log message severity levels."""

    INVALID = LOG_PRIORITY_INVALID
    TRACE = LOG_PRIORITY_TRACE
    VERBOSE = LOG_PRIORITY_VERBOSE
    DEBUG = LOG_PRIORITY_DEBUG
    INFO = LOG_PRIORITY_INFO
    WARN = LOG_PRIORITY_WARN
    ERROR = LOG_PRIORITY_ERROR
    CRITICAL = LOG_PRIORITY_CRITICAL
    COUNT = LOG_PRIORITY_COUNT


class LogCategory(IntEnum):
    """Predefined SDL3 log categories."""

    APPLICATION = LOG_CATEGORY_APPLICATION
    ERROR = LOG_CATEGORY_ERROR
    ASSERT = LOG_CATEGORY_ASSERT
    SYSTEM = LOG_CATEGORY_SYSTEM
    AUDIO = LOG_CATEGORY_AUDIO
    VIDEO = LOG_CATEGORY_VIDEO
    RENDER = LOG_CATEGORY_RENDER
    INPUT = LOG_CATEGORY_INPUT
    TEST = LOG_CATEGORY_TEST
    CUSTOM = LOG_CATEGORY_CUSTOM


class PowerState(IntEnum):
    """System power/battery state."""

    ERROR = POWERSTATE_ERROR
    UNKNOWN = POWERSTATE_UNKNOWN
    ON_BATTERY = POWERSTATE_ON_BATTERY
    NO_BATTERY = POWERSTATE_NO_BATTERY
    CHARGING = POWERSTATE_CHARGING
    CHARGED = POWERSTATE_CHARGED


@dataclass(frozen=True)
class PowerInfo:
    """Snapshot of the system power state."""

    state: PowerState
    seconds_left: int
    percent: int


@dataclass(frozen=True)
class Locale:
    """Preferred user locale reported by the operating system."""

    language: str
    country: str | None


@dataclass(frozen=True)
class CpuInfo:
    """CPU topology and SIMD feature flags."""

    logical_cores: int
    cache_line_size: int
    system_ram_mb: int
    has_sse: bool
    has_sse2: bool
    has_avx: bool
    has_avx2: bool
    has_neon: bool


def clipboard_get_text() -> str:
    """Return UTF-8 text from the clipboard."""
    return sys_clipboard_get_text()


def clipboard_set_text(text: str) -> None:
    """Put UTF-8 text into the clipboard."""
    sys_clipboard_set_text(text)


def clipboard_has_text() -> bool:
    """Return True if the clipboard contains non-empty text."""
    return sys_clipboard_has_text()


def clipboard_clear() -> None:
    """Clear the clipboard data."""
    sys_clipboard_clear()


def get_hint(name: str) -> str | None:
    """Return the value of an SDL hint, or None if unset."""
    return sys_get_hint(name)


def set_hint(name: str, value: str, priority: HintPriority | int = HintPriority.NORMAL) -> bool:
    """Set an SDL hint with the given priority."""
    return sys_set_hint(name, value, int(priority))


def reset_hint(name: str) -> bool:
    """Reset an SDL hint to its default value."""
    return sys_reset_hint(name)


def log(
    message: str,
    category: LogCategory | int = LogCategory.APPLICATION,
    priority: LogPriority | int = LogPriority.INFO,
) -> None:
    """Emit a log message through SDL3's logging facility."""
    sys_log(message, int(category), int(priority))


def set_log_priority(category: LogCategory | int, priority: LogPriority | int) -> None:
    """Set the minimum priority for a log category."""
    sys_set_log_priority(int(category), int(priority))


def get_log_priority(category: LogCategory | int) -> LogPriority:
    """Return the current priority for a log category."""
    return LogPriority(sys_get_log_priority(int(category)))


def reset_log_priorities() -> None:
    """Reset all log category priorities to their defaults."""
    sys_reset_log_priorities()


def power_info() -> PowerInfo:
    """Return the current system power/battery state."""
    state, seconds_left, percent = sys_power_info()
    return PowerInfo(state=PowerState(state), seconds_left=seconds_left, percent=percent)


def locales() -> list[Locale]:
    """Return the user's preferred locales in priority order."""
    return [Locale(language=lang, country=country) for lang, country in sys_locales()]


def cpu_info() -> CpuInfo:
    """Return CPU topology, memory size, and SIMD feature flags."""
    raw = sys_cpu_info()
    return CpuInfo(
        logical_cores=int(raw["logical_cores"]),
        cache_line_size=int(raw["cache_line_size"]),
        system_ram_mb=int(raw["system_ram_mb"]),
        has_sse=bool(raw["has_sse"]),
        has_sse2=bool(raw["has_sse2"]),
        has_avx=bool(raw["has_avx"]),
        has_avx2=bool(raw["has_avx2"]),
        has_neon=bool(raw["has_neon"]),
    )


def open_url(url: str) -> None:
    """Open a URL or URI using the platform's default handler."""
    sys_open_url(url)


__all__: list[str] = [
    "CpuInfo",
    "HintPriority",
    "Locale",
    "LogCategory",
    "LogPriority",
    "PowerInfo",
    "PowerState",
    "clipboard_clear",
    "clipboard_get_text",
    "clipboard_has_text",
    "clipboard_set_text",
    "cpu_info",
    "get_hint",
    "get_log_priority",
    "locales",
    "log",
    "open_url",
    "power_info",
    "reset_hint",
    "reset_log_priorities",
    "set_hint",
    "set_log_priority",
]
