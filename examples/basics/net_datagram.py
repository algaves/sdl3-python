"""UDP datagram send/receive using sdl3.net.

Binds a receiver socket on port 34568 (override with PYSDL3_NET_UDP_PORT),
sends one packet to it from an ephemeral socket, and prints the payload and
sender address.
"""

from __future__ import annotations

import os

import sdl3

try:
    from sdl3 import net
except ImportError as exc:
    print(f"sdl3.net is not available in this build: {exc}")
    raise SystemExit(0) from exc

PORT = int(os.environ.get("PYSDL3_NET_UDP_PORT", "34568"))


def main() -> None:
    try:
        with net.DatagramSocket(PORT) as receiver, net.DatagramSocket() as sender:
            sender.send(b"hello over UDP", "127.0.0.1", PORT)
            packet = receiver.receive(timeout_ms=2000)
            if packet is None:
                raise SystemExit("timed out waiting for the UDP packet")
            data, address, port = packet
            text = data.decode("utf-8", "replace")
            print(f"received {len(data)} bytes from {address}:{port}: {text}")
            if data != b"hello over UDP":
                raise SystemExit("unexpected UDP payload")
    except sdl3.SdlError as exc:
        raise SystemExit(f"network error: {exc}") from exc


if __name__ == "__main__":
    main()
