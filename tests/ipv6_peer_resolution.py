#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify XLX peer family preference and retry using dual-stack localhost."""

import argparse
import os
import selectors
import socket
import subprocess
import tempfile
from contextlib import ExitStack
from pathlib import Path

from ipv6 import build, reserve_ports, setup_ini, udp_socket, wait_start


DUAL_STACK = (socket.AF_INET, socket.AF_INET6)

# Keep DNS local and deterministic even when /etc/hosts lacks dual-stack localhost.
DNS_FIXTURE = r"""
#define _GNU_SOURCE
#include <dlfcn.h>
#include <netdb.h>
#include <string.h>

int getaddrinfo(const char *host, const char *service, const struct addrinfo *hints,
                struct addrinfo **result)
{
    int (*lookup)(const char *, const char *, const struct addrinfo *, struct addrinfo **) =
        dlsym(RTLD_NEXT, "getaddrinfo");
    if (host == NULL || strcmp(host, "peer-resolution.test") != 0)
        return lookup(host, service, hints, result);

    struct addrinfo *v6;
    int status = lookup("::1", service, hints, &v6);
    if (status != 0)
        return status;
    status = lookup("127.0.0.1", service, hints, result);
    if (status != 0) {
        freeaddrinfo(v6);
        return status;
    }
    struct addrinfo *last = *result;
    while (last->ai_next != NULL)
        last = last->ai_next;
    last->ai_next = v6;
    return 0;
}
"""


def receive_attempt(selector, expected_family):
    ready = selector.select(12)
    assert ready, f"No XLX connection attempt over {expected_family.name}"
    assert len(ready) == 1, "XLXd attempted the same link over both families"
    key, _ = ready[0]
    packet, origin = key.fileobj.recvfrom(512)
    assert key.data == expected_family, f"Expected {expected_family.name}, got {key.data.name}"
    assert len(packet) == 39 and packet.startswith(b"L"), packet
    return key.fileobj, origin


def check_preference(binary, fixture, parent, name, preference, listeners, expected):
    directory = parent / name
    directory.mkdir()
    log = directory / "xlxd.log"
    with ExitStack() as stack:
        reservations = stack.enter_context(ExitStack())
        ports = reserve_ports(reservations)
        peer4 = udp_socket(stack, socket.AF_INET)
        peer_port = peer4.getsockname()[1]
        peer6 = udp_socket(stack, socket.AF_INET6, peer_port)
        selector = stack.enter_context(selectors.DefaultSelector())
        selector.register(peer4, selectors.EVENT_READ, socket.AF_INET)
        selector.register(peer6, selectors.EVENT_READ, socket.AF_INET6)

        settings = setup_ini(directory, listeners, ports, {})
        settings.write_text(settings.read_text().replace("ADDRESS_FAMILY=ipv6-first",
                                                        f"ADDRESS_FAMILY={preference}"))
        (directory / "INTERLINK").write_text(
            "XLX002 [::1]:65536 A\n"
            "XLX003 [::1]:23junk A\n"
            "XLX004 [::1:12345 A\n"
            "XLX005 bad:host:123 A\n"
            f"XLX006 {'a' * 300} A\n"
            f"XLX001,peer-resolution.test:{peer_port},A"
        )
        reservations.close()

        with log.open("w") as output, subprocess.Popen(
            [binary, settings], stdout=output, stderr=subprocess.STDOUT,
            env={**os.environ, "LD_PRELOAD": str(fixture)},
        ) as xlxd:
            try:
                wait_start(xlxd, log)
                # Leave the preferred address unanswered so the next attempt
                # has to use the next eligible address.
                attempts = [receive_attempt(selector, family) for family in expected]
                peer, origin = attempts[-1]
                ack = b"AXLX001  " + bytes([2, 7, 2]) + b"A" + bytes(26)
                peer.sendto(ack, origin)
                peer.settimeout(3)
                keepalive, _ = peer.recvfrom(512)
                assert keepalive.startswith(b"XLX999"), keepalive
                if expected[0] != expected[-1]:
                    delayed_peer, delayed_origin = attempts[0]
                    delayed_peer.sendto(ack, delayed_origin)
                    with selectors.DefaultSelector() as late_reply:
                        late_reply.register(delayed_peer, selectors.EVENT_READ)
                        assert not late_reply.select(2.5), "Delayed ACK created a second peer link"
                assert log.read_text().count("Gatekeeper: invalid endpoint") == 5
                print(f"{name}: passed", flush=True)
            except Exception:
                print(log.read_text())
                raise
            finally:
                xlxd.terminate()
                try:
                    xlxd.wait(timeout=6)
                except subprocess.TimeoutExpired:
                    xlxd.kill()


def check_invalid_list(binary, parent):
    directory = parent / "invalid-list"
    directory.mkdir()
    log = directory / "xlxd.log"
    with ExitStack() as stack:
        reservations = stack.enter_context(ExitStack())
        ports = reserve_ports(reservations)
        settings = setup_ini(directory, DUAL_STACK, ports, {})
        (directory / "INTERLINK").write_text("XLX001 [::1]:65536 A")
        reservations.close()

        with log.open("w") as output, subprocess.Popen(
            [binary, settings], stdout=output, stderr=subprocess.STDOUT
        ) as xlxd:
            try:
                wait_start(xlxd, log)
                for family, host in ((socket.AF_INET, "127.0.0.1"), (socket.AF_INET6, "::1")):
                    peer = udp_socket(stack, family)
                    peer.connect((host, ports["XLX"]))
                    peer.settimeout(3)
                    peer.send(b"LXLX001  " + bytes([2, 7, 2]) + b"A" + bytes(26))
                    assert peer.recv(512).startswith(b"NXLX999")
                print("Malformed interlink policy: passed", flush=True)
            except Exception:
                print(log.read_text())
                raise
            finally:
                xlxd.terminate()
                try:
                    xlxd.wait(timeout=6)
                except subprocess.TimeoutExpired:
                    xlxd.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--binary", type=lambda path: Path(path).resolve(),
                        help="existing foreground XLXd test executable")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="xlxd-peer-test-") as temporary:
        directory = Path(temporary)
        fixture = directory / "peer-dns.so"
        subprocess.run(["cc", "-shared", "-fPIC", "-xc", "-", "-o", fixture, "-ldl"],
                       input=DNS_FIXTURE, text=True, check=True)
        binary = args.binary or build(directory, args.jobs)
        check_preference(binary, fixture, directory, "IPv6 first", "ipv6-first", DUAL_STACK,
                         (socket.AF_INET6, socket.AF_INET))
        check_preference(binary, fixture, directory, "IPv4 first", "ipv4-first", DUAL_STACK,
                         (socket.AF_INET, socket.AF_INET6))
        check_preference(binary, fixture, directory, "IPv4 only", "ipv4-only", DUAL_STACK,
                         (socket.AF_INET, socket.AF_INET))
        check_preference(binary, fixture, directory, "IPv6 listener", "ipv4-first", (socket.AF_INET6,),
                         (socket.AF_INET6, socket.AF_INET6))
        check_preference(binary, fixture, directory, "IPv4 listener", "ipv6-first", (socket.AF_INET,),
                         (socket.AF_INET, socket.AF_INET))
        check_invalid_list(binary, directory)


if __name__ == "__main__":
    main()
