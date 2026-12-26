#!/usr/bin/env python3
"""A network interface with a cable to a port of the emulated switch: tap.py ADDRESS/BITS LOCAL_UDP PEER_UDP

Needs its own network namespace (unshare -rn, or a container with NET_ADMIN). The emulator's end is
`-port 2=127.0.0.1:PEER_UDP,peer=127.0.0.1:LOCAL_UDP`. While the file named in GS105E_LOSS exists, one packet in eight is
lost, each way."""

import fcntl
import ipaddress
import os
import random
import select
import socket
import struct
import sys

SIOCSIFFLAGS, SIOCSIFADDR, SIOCSIFNETMASK, TUNSETIFF = 0x8914, 0x8916, 0x891C, 0x400454CA


def main(address, local, peer):
    iface = ipaddress.ip_interface(address)
    tap = os.open("/dev/net/tun", os.O_RDWR)
    fcntl.ioctl(tap, TUNSETIFF, struct.pack("16sH14x", b"switch0", 0x1002))
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    def set_address(request, ip):
        fcntl.ioctl(s, request, struct.pack("16sHH4s8x", b"switch0", socket.AF_INET, 0, ip.packed))

    set_address(SIOCSIFADDR, iface.ip)
    set_address(SIOCSIFNETMASK, iface.netmask)
    fcntl.ioctl(s, SIOCSIFFLAGS, struct.pack("16sH14x", b"switch0", 0x41))
    fcntl.ioctl(s, SIOCSIFFLAGS, struct.pack("16sH14x", b"lo", 0x49))
    s.bind(("127.0.0.1", int(local)))
    print("ready", flush=True)
    loss = os.environ.get("GS105E_LOSS", "")
    while True:
        for ready in select.select([tap, s], [], [])[0]:
            try:
                frame = s.recv(2000) if ready is s else os.read(tap, 2000).ljust(60, b"\0")
                if loss and random.random() < 1 / 8 and os.path.exists(loss):
                    continue
                if ready is s:
                    os.write(tap, frame)
                else:
                    s.sendto(frame, ("127.0.0.1", int(peer)))
            except OSError:      # the emulator is not there (yet)
                pass


main(*sys.argv[1:])
