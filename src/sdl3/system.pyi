from __future__ import annotations

from dataclasses import dataclass
from enum import IntEnum

class HintPriority(IntEnum):
    DEFAULT = 0
    NORMAL = 1
    OVERRIDE = 2

class LogPriority(IntEnum):
    INVALID = 0
    TRACE = 1
    VERBOSE = 2
    DEBUG = 3
    INFO = 4
    WARN = 5
    ERROR = 6
    CRITICAL = 7
    COUNT = 8

class LogCategory(IntEnum):
    APPLICATION = 0
    ERROR = 1
    ASSERT = 2
    SYSTEM = 3
    AUDIO = 4
    VIDEO = 5
    RENDER = 6
    INPUT = 7
    TEST = 8
    CUSTOM = 19

class PowerState(IntEnum):
    ERROR = -1
    UNKNOWN = 0
    ON_BATTERY = 1
    NO_BATTERY = 2
    CHARGING = 3
    CHARGED = 4

@dataclass(frozen=True)
class PowerInfo:
    state: PowerState
    seconds_left: int
    percent: int

@dataclass(frozen=True)
class Locale:
    language: str
    country: str | None

@dataclass(frozen=True)
class CpuInfo:
    logical_cores: int
    cache_line_size: int
    system_ram_mb: int
    has_sse: bool
    has_sse2: bool
    has_avx: bool
    has_avx2: bool
    has_neon: bool

def clipboard_get_text() -> str: ...
def clipboard_set_text(text: str) -> None: ...
def clipboard_has_text() -> bool: ...
def clipboard_clear() -> None: ...
def get_hint(name: str) -> str | None: ...
def set_hint(name: str, value: str, priority: HintPriority | int = HintPriority.NORMAL) -> bool: ...
def reset_hint(name: str) -> bool: ...
def log(
    message: str,
    category: LogCategory | int = LogCategory.APPLICATION,
    priority: LogPriority | int = LogPriority.INFO,
) -> None: ...
def set_log_priority(category: LogCategory | int, priority: LogPriority | int) -> None: ...
def get_log_priority(category: LogCategory | int) -> LogPriority: ...
def reset_log_priorities() -> None: ...
def power_info() -> PowerInfo: ...
def locales() -> list[Locale]: ...
def cpu_info() -> CpuInfo: ...
def open_url(url: str) -> None: ...
def get_android_sdk_version() -> int: ...
def get_android_internal_storage_path() -> str: ...
def get_android_external_storage_path() -> str: ...
def get_android_external_storage_state() -> int: ...
def get_android_cache_path() -> str: ...
def send_android_back_button() -> None: ...
def get_android_jni_env() -> int: ...
def get_android_activity() -> int: ...
