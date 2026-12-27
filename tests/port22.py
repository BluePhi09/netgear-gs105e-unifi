"""The controller's side of an adoption by connection, for tests/unifi.py: hearing the switch's announcements, and
connecting to its port 22."""

import json
import socket
import ssl
import time


class Announcements:
    """What the switch says about itself on UDP port 10001, as a controller hears it."""

    def __init__(self):
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.bind(("", 10001))

    def next(self, seconds=90):
        """[(type, value), ...]"""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.s.settimeout(max(0.01, end - time.monotonic()))
            try:
                data, who = self.s.recvfrom(2000)
            except TimeoutError:
                break
            if data[:2] != b"\2\6":
                continue                     # its question for controllers
            assert who == ("192.168.0.239", 10001) and int.from_bytes(data[2:4]) == len(data) - 4, (who, data)
            items, at = [], 4
            while at < len(data):
                n = int.from_bytes(data[at + 1:at + 3])
                items.append((data[at], data[at + 3:at + 3 + n]))
                at += 3 + n
            return items
        return None


def knock(chunk=0, context=None, seconds=60):
    """Connects to port 22 as a controller does to adopt a switch. `chunk`: the ClientHello in pieces of that size."""
    if not context:                          # the controller does not care who has signed the certificate, either
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.check_hostname, context.verify_mode = False, ssl.CERT_NONE
    raw = socket.create_connection(("192.168.0.239", 22), timeout=seconds)
    raw.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    if chunk:                                # by hand, up to the first answer
        theirs, ours = ssl.MemoryBIO(), ssl.MemoryBIO()
        c = context.wrap_bio(theirs, ours)
        try:
            while True:
                try:
                    c.do_handshake()
                    return raw, c, ours
                except ssl.SSLWantReadError:
                    out = ours.read()
                    for at in range(0, len(out), chunk):
                        raw.sendall(out[at:at + chunk])
                        time.sleep(0.02)
                    got = raw.recv(4096)
                    if not got:
                        theirs.write_eof()
                    theirs.write(got)
        except BaseException:
            raw.close()
            raise
    try:
        return context.wrap_socket(raw)
    except BaseException:
        raw.close()
        raise


def order(key, **more):
    """What the controller says then, and hangs up."""
    return json.dumps({"type": "adopt", "mac": "02:00:00:00:01:05", "device_type": "usw", "ip": "192.168.0.239", "port": 22, "username": "ui", "password": "x",
                       "url": "http://192.168.0.10:8080/inform", "authkey": key.hex(), "key": "{\"a\": 1}", **more}).encode()


def hangs_up(connection):
    """Does the switch close it, whatever it says before that?"""
    try:
        while connection.recv(1000):
            pass
    except TimeoutError:
        return False
    except OSError:                          # a reset, or an alert
        pass
    return True
