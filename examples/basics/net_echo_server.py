"""TCP echo server using sdl3.net.

Listens on 127.0.0.1 port 34567 (override with PYSDL3_NET_PORT), accepts one
client, prints the received message, echoes it back, and exits.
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


def main() -> None:
    try:
        with net.Server(PORT) as server:
            print(f"listening on port {PORT}; waiting for a client...")
            conn = server.accept(timeout_ms=30000)
            if conn is None:
                raise SystemExit("timed out waiting for a client")
            print(f"accepted connection from {conn.address}")
            with conn:
                data = conn.recv(4096, timeout_ms=10000)
                if not data:
                    raise SystemExit("client connected but sent no data")
                print(f"received {len(data)} bytes: {data.decode('utf-8', 'replace').strip()}")
                conn.send(data)
                print(f"echoed {len(data)} bytes")
    except sdl3.SdlError as exc:
        raise SystemExit(f"network error: {exc}") from exc


if __name__ == "__main__":
    main()
