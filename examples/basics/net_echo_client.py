"""TCP echo client using sdl3.net.

Connects to the matching net_echo_server.py on 127.0.0.1 port 34567
(override with PYSDL3_NET_PORT), sends one message, and prints the echo.
"""

from __future__ import annotations

import os

import sdl3

try:
    from sdl3 import net
except ImportError as exc:
    print(f"sdl3.net is not available in this build: {exc}")
    raise SystemExit(0) from exc

PORT = int(os.environ.get("PYSDL3_NET_PORT", "34567"))
MESSAGE = b"hello from sdl3-python net\n"


def main() -> None:
    try:
        with net.connect("127.0.0.1", PORT, timeout_ms=5000) as conn:
            print(f"connected to {conn.address}:{PORT}")
            conn.send(MESSAGE)
            reply = conn.recv(4096, timeout_ms=5000)
            if not reply:
                raise SystemExit("no echo received before timeout/close")
            print(f"echoed back: {reply.decode('utf-8', 'replace').strip()}")
    except sdl3.SdlError as exc:
        raise SystemExit(f"network error: {exc}") from exc


if __name__ == "__main__":
    main()
