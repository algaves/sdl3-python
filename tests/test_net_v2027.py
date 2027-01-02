"""sdl3.net: waiting, drainage, local addresses and loss simulation (issue #61).

Localhost only.
"""

from __future__ import annotations

import functools
import os
import signal
import socket
import threading
import time
from typing import Any, Iterator

os.environ.setdefault("SDL_VIDEODRIVER", "dummy")
os.environ.setdefault("SDL_AUDIODRIVER", "dummy")

import pytest

import sdl3

try:
    from sdl3 import net
except ImportError:
    pytest.skip("sdl3.net is not built", allow_module_level=True)


@pytest.fixture(autouse=True)
def _quit() -> Iterator[None]:
    yield
    sdl3.quit()


def _free_port(kind: int = socket.SOCK_STREAM) -> int:
    with socket.socket(socket.AF_INET, kind) as sock:
        sock.bind(("127.0.0.1", 0))
        return int(sock.getsockname()[1])


def _pair() -> tuple[Any, Any, Any]:
    port = _free_port()
    server = net.Server(port)
    client = net.connect("127.0.0.1", port, timeout_ms=5000)
    peer = server.accept(timeout_ms=5000)
    assert peer is not None
    return server, client, peer


def _later(delay: float, func: Any, *args: Any) -> threading.Timer:
    timer = threading.Timer(delay, func, args)
    timer.start()
    return timer


def _fill(stream: Any) -> None:
    """Queue more than the kernel buffers of an unread localhost connection hold."""
    chunk = bytes(1024 * 1024)
    for _ in range(128):
        stream.send(chunk)
        if stream.pending_writes > 4 * len(chunk):
            return
    pytest.skip("could not fill the socket buffers")


def test_version_and_namespace() -> None:
    version = net.get_version()
    assert len(version) == 3
    assert version[0] == 3
    assert len(sdl3.get_version()) == 3
    assert not [name for name in dir(sdl3) if name.startswith("net_")]


def test_local_addresses_and_compare() -> None:
    addresses = net.get_local_addresses()
    assert isinstance(addresses, list)
    for address in addresses:
        assert isinstance(address, net.Address)
        assert str(address)
    one = net.resolve_hostname("127.0.0.1", timeout_ms=5000)
    same = net.resolve_hostname("127.0.0.1", timeout_ms=5000)
    two = net.resolve_hostname("127.0.0.2", timeout_ms=5000)
    assert net.compare_addresses(one, same) == 0
    assert net.compare_addresses(one, two) == -1
    assert net.compare_addresses(two, one) == 1
    ordered = sorted([two, one], key=functools.cmp_to_key(net.compare_addresses))
    assert ordered == [one, two]
    with pytest.raises(TypeError):
        net.compare_addresses(one, "127.0.0.1")  # type: ignore[arg-type]
    sdl3.quit()
    for address in [one, *addresses]:
        with pytest.raises(ValueError, match="closed"):
            _ = address.address
    with pytest.raises(ValueError, match="closed"):
        net.compare_addresses(one, one)
    assert isinstance(net.get_local_addresses(), list)


def test_wait_any_returns_ready_sockets() -> None:
    server, client, peer = _pair()
    udp_port = _free_port(socket.SOCK_DGRAM)
    udp = net.DatagramSocket(udp_port)
    everything = [server, client, peer, udp]
    assert net.wait_any(everything, timeout_ms=0) == []
    started = time.monotonic()
    assert net.wait_any(everything, timeout_ms=100) == []
    assert time.monotonic() - started >= 0.09

    client.send(b"ping")
    assert net.wait_any(everything, timeout_ms=5000) == [peer]
    # Generators and duplicates work; results keep the given order.
    assert net.wait_any((s for s in [peer, client, peer]), timeout_ms=0) == [peer, peer]
    with net.DatagramSocket() as sender:
        sender.send(b"dgram", "127.0.0.1", udp_port)
    port = server_port(server)
    second = net.connect("127.0.0.1", port, timeout_ms=5000)
    deadline = time.monotonic() + 5
    ready: list[Any] = []
    while len(ready) < 3 and time.monotonic() < deadline:
        ready = net.wait_any(everything, timeout_ms=100)
    assert ready == [server, peer, udp]
    assert peer.recv(timeout_ms=0) == b"ping"
    accepted = server.accept(timeout_ms=0)
    assert accepted is not None
    assert udp.recv(timeout_ms=0) is not None
    assert net.wait_any(everything, timeout_ms=0) == []

    # A hangup counts as input, so that recv() reports it.
    client.close()
    assert net.wait_any([peer], timeout_ms=5000) == [peer]
    with pytest.raises(sdl3.SdlError):
        peer.recv(timeout_ms=0)
    second.close()


def server_port(server: Any) -> int:
    return int(repr(server).split("=")[1].rstrip(">"))


def test_wait_any_arguments() -> None:
    assert net.wait_any([]) == []
    assert net.wait_any([], timeout_ms=-1) == []
    with pytest.raises(TypeError):
        net.wait_any(1)  # type: ignore[call-overload]
    with pytest.raises(TypeError, match="Server, Stream or DatagramSocket"):
        net.wait_any([object()])  # type: ignore[list-item]
    server, client, peer = _pair()
    client.close()
    for closed in ([client], [server, peer, client]):
        with pytest.raises(ValueError, match="Stream is closed"):
            net.wait_any(closed, timeout_ms=0)
    server.close()
    with pytest.raises(ValueError, match="Server is closed"):
        net.wait_any([server])
    udp = net.DatagramSocket()
    udp.close()
    with pytest.raises(ValueError, match="DatagramSocket is closed"):
        net.wait_any([udp])


@pytest.mark.parametrize("which", ["server", "stream", "datagram"])
def test_wait_any_close_from_another_thread(which: str) -> None:
    server, client, peer = _pair()
    victim = {"server": server, "stream": peer, "datagram": net.DatagramSocket()}[which]
    timer = _later(0.1, victim.close)
    with pytest.raises(ValueError, match="closed"):
        net.wait_any([victim])
    timer.join()
    client.close()


def test_wait_any_quit_from_another_thread() -> None:
    server, client, peer = _pair()
    timer = _later(0.1, sdl3.quit)
    with pytest.raises(ValueError, match="closed"):
        net.wait_any([server, client, peer])
    timer.join()


def test_wait_any_lets_other_threads_send() -> None:
    _server, client, peer = _pair()
    ticks: list[int] = []

    def work() -> None:
        for i in range(20):
            time.sleep(0.005)
            ticks.append(i)
        client.send(b"from thread")

    thread = threading.Thread(target=work)
    thread.start()
    assert net.wait_any([peer], timeout_ms=5000) == [peer]
    thread.join()
    assert len(ticks) == 20
    assert peer.recv(timeout_ms=0) == b"from thread"


def test_wait_any_caller_may_change_its_list() -> None:
    _server, client, peer = _pair()
    sockets = [peer]
    first = _later(0.05, sockets.clear)
    second = _later(0.15, client.send, b"x")
    assert net.wait_any(sockets, timeout_ms=5000) == [peer]
    first.join()
    second.join()


@pytest.mark.skipif(not hasattr(signal, "setitimer"), reason="needs SIGALRM")
@pytest.mark.parametrize("call", ["wait_any", "wait_drained"])
def test_infinite_wait_is_interruptible(call: str) -> None:
    _server, client, peer = _pair()
    if call == "wait_drained":
        _fill(client)

    def interrupt(_signum: int, _frame: Any) -> None:
        raise KeyboardInterrupt

    wait = (
        client.wait_drained if call == "wait_drained" else functools.partial(net.wait_any, [peer])
    )
    previous = signal.signal(signal.SIGALRM, interrupt)
    try:
        signal.setitimer(signal.ITIMER_REAL, 0.2)
        with pytest.raises(KeyboardInterrupt):
            wait()
    finally:
        signal.setitimer(signal.ITIMER_REAL, 0)
        signal.signal(signal.SIGALRM, previous)


def test_pending_writes_and_wait_drained() -> None:
    _server, client, peer = _pair()
    assert client.pending_writes == 0
    assert client.wait_drained(timeout_ms=0) is True
    assert client.wait_drained() is True
    _fill(client)
    assert client.pending_writes > 0
    assert client.wait_drained(timeout_ms=0) is False
    started = time.monotonic()
    assert client.wait_drained(timeout_ms=50) is False
    assert time.monotonic() - started >= 0.04

    stop = threading.Event()

    def drain() -> None:
        while not stop.is_set():
            if not peer.recv(1024 * 1024, timeout_ms=0):
                time.sleep(0.001)

    thread = threading.Thread(target=drain)
    thread.start()
    try:
        assert client.wait_drained(timeout_ms=30000) is True
        assert client.pending_writes == 0
    finally:
        stop.set()
        thread.join()


@pytest.mark.parametrize("how", ["close", "quit"])
def test_wait_drained_torn_down_from_another_thread(how: str) -> None:
    _server, client, _peer = _pair()
    _fill(client)
    timer = _later(0.1, client.close if how == "close" else sdl3.quit)
    with pytest.raises(ValueError, match="closed"):
        client.wait_drained()
    timer.join()


def test_stream_use_after_close() -> None:
    _server, client, _peer = _pair()
    client.close()
    with pytest.raises(ValueError, match="closed"):
        _ = client.pending_writes
    with pytest.raises(ValueError, match="closed"):
        client.wait_drained()
    with pytest.raises(ValueError, match="closed"):
        client.simulate_packet_loss(0)
    udp = net.DatagramSocket()
    udp.close()
    with pytest.raises(ValueError, match="closed"):
        udp.simulate_packet_loss(0)


def test_packet_loss_arguments() -> None:
    _server, client, _peer = _pair()
    with net.DatagramSocket() as udp:
        functions = (
            client.simulate_packet_loss,
            udp.simulate_packet_loss,
            net.simulate_resolution_loss,
        )
        for function in functions:
            for bad in (-1, 101):
                with pytest.raises(ValueError, match=r"0\.\.100"):
                    function(bad)
            with pytest.raises(TypeError):
                function("5")  # type: ignore[arg-type]
            function(percent=100)
            function(0)


def test_stream_loss_delays_but_delivers() -> None:
    _server, client, peer = _pair()
    client.simulate_packet_loss(100)
    client.send(b"late")
    client.simulate_packet_loss(0)
    assert client.wait_drained(timeout_ms=5000) is True
    assert net.wait_any([peer], timeout_ms=5000) == [peer]
    assert peer.recv(timeout_ms=0) == b"late"


def test_datagram_loss_drops_packets() -> None:
    port = _free_port(socket.SOCK_DGRAM)
    with net.DatagramSocket(port) as receiver, net.DatagramSocket() as sender:
        sender.simulate_packet_loss(100)
        # Each packet still gets through about once in 101 tries.
        for _ in range(50):
            sender.send(b"lost", "127.0.0.1", port)
        received = 0
        while receiver.recv(timeout_ms=50) is not None:
            received += 1
        assert received < 25
        sender.simulate_packet_loss(0)
        sender.send(b"kept", "127.0.0.1", port)
        packet = receiver.recv(timeout_ms=5000)
        assert packet is not None
        assert packet[0] == b"kept"


def test_resolution_loss() -> None:
    net.simulate_resolution_loss(100)
    try:
        # Delayed by at least 250 ms, then (nearly always) failed.
        with pytest.raises(sdl3.SdlError):
            net.resolve_hostname("127.0.0.1", timeout_ms=100)
    finally:
        net.simulate_resolution_loss(0)
    assert net.resolve_hostname("127.0.0.1", timeout_ms=10000).address == "127.0.0.1"
