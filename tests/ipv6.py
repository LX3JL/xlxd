#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and exercise XLXd on private loopback. Run with python3 tests/ipv6.py."""

import argparse
import errno
import json
import re
import shutil
import socket
import subprocess
import tempfile
import time
from contextlib import ExitStack
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOOPBACK = {socket.AF_INET: "127.0.0.1", socket.AF_INET6: "::1"}
PORT_KEYS = (
    "DEXTRA", "DPLUS", "DCS", "XLX", "DMRPLUS", "DMRMMDVM", "YSF", "IMRS", "M17",
    "G3_PRESENCE", "G3_CONFIG", "G3_DV", "TRANSCODER", "JSON",
)
FILE_KEYS = ("WHITELIST", "BLACKLIST", "INTERLINK", "TERMINAL", "DMRIDDB", "YSFNODEDB", "NXDNIDDB")
KEY = b"local-loopback-test-key-0123456789"


def build(directory, jobs):
    source = directory / "src"
    shutil.copytree(ROOT / "src", source, ignore=shutil.ignore_patterns("*.o", "xlxd"))
    header = source / "main.h"
    content = header.read_text()
    content = re.sub(r"^#define RUN_AS_DAEMON\b", "// #define RUN_AS_DAEMON", content, flags=re.M)
    content = content.replace("//#define DEBUG_NO_G3_ICMP_SOCKET", "#define DEBUG_NO_G3_ICMP_SOCKET")
    content = re.sub(r"(_USE_RLX_SERVER\s+)1\b", r"\g<1>0", content)
    header.write_text(content)
    subprocess.run(["make", "-s", f"-j{jobs}", "-C", source], check=True)
    return source / "xlxd"


def endpoint(family, port):
    host = LOOPBACK[family]
    return f"[{host}]:{port}" if family == socket.AF_INET6 else f"{host}:{port}"


def udp_socket(stack, family, port=0):
    sock = stack.enter_context(socket.socket(family, socket.SOCK_DGRAM))
    if family == socket.AF_INET6:
        sock.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
    sock.bind((LOOPBACK[family], port))
    return sock


def reserve_ports(stack):
    ports = {}
    for key in PORT_KEYS:
        for _ in range(32):
            with ExitStack() as attempt:
                v4 = udp_socket(attempt, socket.AF_INET)
                port = v4.getsockname()[1]
                try:
                    udp_socket(attempt, socket.AF_INET6, port)
                except OSError as error:
                    if error.errno != errno.EADDRINUSE:
                        raise
                    continue
                stack.enter_context(attempt.pop_all())
                ports[key] = port
                break
        else:
            raise RuntimeError(f"No free dual-stack UDP port for {key}")
    return ports


def setup_ini(directory, families, port, peers):
    for name in FILE_KEYS:
        (directory / name).touch()
    (directory / "INTERLINK").write_text(
        "".join(f"{call.decode().strip()} {endpoint(family, sock.getsockname()[1])} A\n"
                for family, (call, sock) in peers.items())
    )
    v4 = LOOPBACK[socket.AF_INET] if socket.AF_INET in families else ""
    v6 = LOOPBACK[socket.AF_INET6] if socket.AF_INET6 in families else ""
    monitor = "127.0.0.1" if families == (socket.AF_INET,) else "::1"
    settings = directory / "xlxd.ini"
    settings.write_text(
        f"[Reflector]\nCALLSIGN=XLX999\nLISTEN_IP={v4}\nLISTEN_IPV6={v6}\n"
        "TRANSCODER_HOST=127.0.0.1\n"
        "[Network]\nADDRESS_FAMILY=ipv6-first\n"
        f"[JSON]\nENABLE=1\nBIND_IP={monitor}\nAPIKEY={KEY.decode()}\n[Ports]\n"
        + "".join(f"{name}_PORT={number}\n" for name, number in port.items())
        + "[Files]\n"
        + "".join(f"{name}_PATH={directory}/{name}\n" for name in ("PID", "XML", *FILE_KEYS))
    )
    return settings


def receive(sock, matches, timeout=3):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        sock.settimeout(deadline - time.monotonic())
        packet = sock.recv(8192)
        if matches(packet):
            return packet
    raise TimeoutError("matching UDP packet not received")


def wait_start(process, log):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"XLXd exited with {process.returncode}")
        if "started and listening" in log.read_text():
            return
        time.sleep(0.05)
    raise TimeoutError("XLXd did not start")


def dstar_voice(source, destination, call, stream_id):
    stream = stream_id.to_bytes(2, "little")
    header = b"\x80\0\0\0XRF999 A" + call[:7] + b"BCQCQCQ  " + call + b"TEST\0\0"
    header_prefix = b"DSVT\x10\0\0\0\x20\0\x01\x02" + stream
    source.send(header_prefix + header)
    receive(destination, lambda p: len(p) == 56 and p.startswith(header_prefix[:5]) and p[12:14] == stream)

    frame_prefix = b"DSVT\x20\0\0\0\x20\0\x01\x02" + stream
    ambe = bytes.fromhex("9e8d3288261a3f61e8")
    source.send(frame_prefix + b"\x00" + ambe + bytes(3))
    voice = receive(destination, lambda p: len(p) == 27 and p[12:14] == stream and not p[14] & 0x40)
    assert voice[15:24] == ambe, voice.hex()

    source.send(frame_prefix + b"\x41" + bytes.fromhex("55c87a000000000000251ac6"))
    receive(destination, lambda p: len(p) == 27 and p[12:14] == stream and p[14] & 0x40)
    # DExtra caches receive targets for one second, excluding the client
    # that was transmitting when the cache was built.
    time.sleep(1.1)


def check_unbound(family, port, call):
    with socket.socket(family, socket.SOCK_DGRAM) as client:
        client.connect((LOOPBACK[family], port))
        client.settimeout(0.35)
        try:
            client.send(call + b"BA\0")
            response = client.recv(100)
        except (ConnectionRefusedError, TimeoutError):
            return
        raise AssertionError(f"Disabled family received a DExtra reply: {response!r}")


def check_http_connector(directory):
    source = ROOT / "src"
    binary = directory / "http-connect"
    subprocess.run(
        ["g++", "-std=c++11", "-pthread", "-I", source, ROOT / "tests/http-connect.cpp",
         source / "chttpconnect.cpp", source / "cconfig.cpp", source / "cip.cpp",
         "-Wl,--wrap=getaddrinfo", "-o", binary],
        check=True,
    )

    def connect(host, port, preference, expected):
        config = directory / "http-test.ini"
        config.write_text(
            f"[Reflector]\nCALLSIGN=XLX999\n[Network]\nADDRESS_FAMILY={preference}\n"
        )
        result = subprocess.run(
            [binary, config, host, str(port)], capture_output=True, text=True, timeout=12
        )
        if expected is None:
            assert result.returncode == 1, result
        else:
            assert result.returncode == 0 and result.stdout.splitlines()[-1] == expected, result

    with socket.socket(socket.AF_INET) as v4, socket.socket(socket.AF_INET6) as v6:
        v6.setsockopt(socket.IPPROTO_IPV6, socket.IPV6_V6ONLY, 1)
        v4.bind(("127.0.0.1", 0))
        port = v4.getsockname()[1]
        v6.bind(("::1", port))
        v4.listen()
        v6.listen()
        connect("loopback.test", port, "ipv6-first", "IPv6")
        connect("loopback.test", port, "ipv4-first", "IPv4")
        connect("::1", port, "ipv4-only", None)
        v6.close()
        connect("loopback.test", port, "ipv6-first", "IPv4")

    with socket.socket(socket.AF_INET6) as v6:
        v6.bind(("::1", 0))
        v6.listen()
        port = v6.getsockname()[1]
        connect("loopback.test", port, "ipv4-first", "IPv6")
        connect("loopback.test", port, "ipv4-only", None)
    print("HTTP family selection and fallback: passed", flush=True)


def check_reflector(binary, root, name, families):
    directory = root / name
    directory.mkdir()
    log = directory / "xlxd.log"
    with ExitStack() as stack:
        reservations = stack.enter_context(ExitStack())
        port = reserve_ports(reservations)
        peers = {}
        for family in families:
            index = 4 if family == socket.AF_INET else 6
            peers[family] = f"XLX00{index}  ".encode(), udp_socket(stack, family)
        settings = setup_ini(directory, families, port, peers)
        reservations.close()

        with log.open("w") as output, subprocess.Popen(
            [binary, settings], stdout=output, stderr=subprocess.STDOUT
        ) as xlxd:
            try:
                wait_start(xlxd, log)
                clients = {}
                for family in families:
                    client = udp_socket(stack, family)
                    client.connect((LOOPBACK[family], port["DEXTRA"]))
                    call = b"N0DX4   " if family == socket.AF_INET else b"N0DX6   "
                    client.send(call + b"BA\0")
                    ack = receive(client, lambda p: p.endswith(b"ACK\0"))
                    assert ack == call + b"BAACK\0", ack
                    clients[family] = client, call

                if len(families) == 2:
                    v4, call4 = clients[socket.AF_INET]
                    v6, call6 = clients[socket.AF_INET6]
                    dstar_voice(v4, v6, call4, 0x1234)
                    dstar_voice(v6, v4, call6, 0x5678)
                else:
                    other = next(family for family in LOOPBACK if family not in families)
                    check_unbound(other, port["DEXTRA"], b"N0OFF   ")

                # Wait for outbound XLX connection requests, then establish both
                # peers before checking that each receives a keepalive.
                for family, (call, peer) in peers.items():
                    peer.connect((LOOPBACK[family], port["XLX"]))
                    receive(peer, lambda p: len(p) == 39 and p[0:1] == b"L", timeout=12)
                    peer.send(b"A" + call + bytes([2, 7, 2]) + b"A" + bytes(26))
                for _, peer in peers.values():
                    receive(peer, lambda p: len(p) == 9 and p.startswith(b"XLX999"))

                monitor_family = socket.AF_INET6 if socket.AF_INET6 in families else socket.AF_INET
                monitor = udp_socket(stack, monitor_family)
                monitor.connect((LOOPBACK[monitor_family], port["JSON"]))
                monitor.send(b"hello " + KEY)
                reply = receive(monitor, lambda p: b'"reflector"' in p)
                assert json.loads(reply.rstrip(b"\0"))["reflector"].strip() == "XLX999"
                print(f"{name}: passed", flush=True)
            except Exception:
                print(log.read_text())
                raise
            finally:
                xlxd.terminate()
                try:
                    xlxd.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    xlxd.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=4, help="parallel C++ build jobs")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="xlxd-ipv6-test-") as temporary:
        directory = Path(temporary)
        check_http_connector(directory)
        binary = build(directory, args.jobs)
        check_reflector(binary, directory, "dual stack", (socket.AF_INET, socket.AF_INET6))
        check_reflector(binary, directory, "IPv4 only", (socket.AF_INET,))
        check_reflector(binary, directory, "IPv6 only", (socket.AF_INET6,))


if __name__ == "__main__":
    main()
