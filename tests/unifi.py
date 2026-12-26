#!/usr/bin/env python3
"""Adoption by a stand-in controller that follows dragoman's description of the protocol. `make -C firmware test`.

Runs in a network namespace of its own; the switch gets 192.168.0.239 from the emulator and the controller is
192.168.0.10, on port 2."""

import http.server
import json
import os
import pathlib
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest

if "GS105E_NS" not in os.environ:
    os.execvpe("unshare", ["unshare", "-rn", sys.executable, *sys.argv], {**os.environ, "GS105E_NS": "1"})

from cryptography.exceptions import InvalidTag  # noqa: E402
from cryptography.hazmat.primitives.ciphers.aead import AESGCM  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
tap = subprocess.Popen([sys.executable, ROOT / "emulator/tap.py", "192.168.0.10/24", "4001", "4000"], stdout=subprocess.PIPE)
tap.stdout.readline()
os.environ["RTL51_ONE_HOST"] = "1"
os.environ["RTL51_PORT"] = "2=127.0.0.1:4000,peer=127.0.0.1:4001 " + " ".join(f"{p}=127.0.0.1:40{p}0,peer=127.0.0.1:40{p}1" for p in (3, 4, 5))
from emulator import Switch, flash  # noqa: E402

DEFAULT = bytes.fromhex("ba86f2bbe107c7c57eb5f2690775c712")
KEY = bytes.fromhex("6b2e1f0c9d8a7b6c5d4e3f2a1b0c9d8e")
SETTINGS = 0xF8000


class Controller:
    def __init__(self):
        self.key, self.adopt, self.queue, self.informs, self.ivs, self.last = None, False, [], [], set(), b""
        self.clock = 1797813601677
        self.replay = None
        outer = self

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_POST(self):
                body = self.rfile.read(int(self.headers["Content-Length"]))
                code, answer = outer.inform(body)
                self.send_response(code)
                self.send_header("Content-Length", str(len(answer)))
                self.end_headers()
                self.wfile.write(answer)

            def log_message(self, *_):
                pass

        self.server = http.server.ThreadingHTTPServer(("192.168.0.10", 8080), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()

    def inform(self, packet):
        assert packet[:4] == b"TNBU" and packet[14:16] == b"\0\x09" and int.from_bytes(packet[36:40]) == len(packet) - 40
        assert packet[16:32] not in self.ivs
        self.ivs.add(packet[16:32])
        for key in (self.key, DEFAULT):
            if not key:
                continue
            try:
                said = json.loads(AESGCM(key).decrypt(packet[16:32], packet[40:], packet[:40]))
                break
            except InvalidTag:
                pass
        else:
            return 400, b""
        self.informs.append((key == DEFAULT, said, len(packet)))
        if key == DEFAULT:
            if self.adopt:
                self.adopt, self.key = False, KEY
                return self.seal(packet, DEFAULT, self.setparam("1111111111111111", f"authkey={KEY.hex()}\n"))
            if self.queue:
                return self.seal(packet, DEFAULT, self.queue.pop(0))
            return 404, b""
        if self.replay:
            return self.seal(packet, key, self.replay)
        return self.seal(packet, key, self.queue.pop(0) if self.queue else {"_type": "noop", "interval": 5})

    def setparam(self, version, extra="", **more):
        self.clock += 1000
        return {"_type": "setparam", "cfgversion": version, "blocked_sta": "", "server_time_in_utc": str(self.clock),
                "mgmt_cfg": f"capability=notif\n{extra}cfgversion={version}\nled_enabled=true\n", **more}

    def message(self, kind, **more):
        self.clock += 1000
        return {"_type": kind, "server_time_in_utc": str(self.clock), **more}

    def seal(self, packet, key, message):
        text = json.dumps(message).encode()
        iv = os.urandom(16)
        head = packet[:14] + b"\0\x09" + iv + (1).to_bytes(4) + (len(text) + 16).to_bytes(4)
        return 200, head + AESGCM(key).encrypt(iv, text, head)

    def until(self, what, check, seconds=60):
        end = time.monotonic() + seconds
        n = len(self.informs)
        while time.monotonic() < end:
            for default, said, _ in self.informs[n:]:
                if check(default, said):
                    return said
            time.sleep(0.1)
        raise AssertionError(f"{what} did not happen; {len(self.informs) - n} informs")


def system_cfg(lines=350):
    return "".join(f"switch.port.{i % 5 + 1}.some.long.setting.{i}=\"enabled\"\n" for i in range(lines))


VLANS = """switch.managementvlan=1
switch.vlan.1.id=1
switch.vlan.1.mode=untagged
switch.vlan.1.status=enabled
switch.vlan.2.id=30
switch.vlan.2.mode=tagged
switch.vlan.2.status=enabled
switch.vlan.1.port.3.mode=exclude
switch.vlan.2.port.3.mode=untagged
switch.port.3.pvid=30
"""


class Port:
    """What is plugged into one of the ports 3 to 5: raw frames."""

    def __init__(self, n):
        self.mac = bytes([2, 0, 0, 0, 9, n])
        self.s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.s.bind(("127.0.0.1", 4001 + 10 * n))
        self.to = ("127.0.0.1", 4000 + 10 * n)

    def send(self, text, vlan=None, to=b"\xff" * 6):
        tag = b"" if vlan is None else b"\x81\x00" + vlan.to_bytes(2)
        self.s.sendto((to + self.mac + tag + b"\x88\xb5" + text).ljust(64, b"\0"), self.to)

    def got(self, text, seconds=1.5):
        """The VLAN tag (0: none) it arrived with, or None."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.s.settimeout(max(0.01, end - time.monotonic()))
            try:
                f = self.s.recv(2000)
            except TimeoutError:
                break
            if text in f:
                return int.from_bytes(f[14:16]) & 0xFFF if f[12:14] == b"\x81\x00" else 0
        return None


class Adoption(unittest.TestCase):
    def setUp(self):
        self.c = Controller()
        self.addCleanup(self.c.close)

    def start(self, s):
        s.up()
        self.assertEqual(s.http("POST", "/controller/192.168.0.10", headers={"X-GS105E": "1"})[0], 200)

    def adopt(self, s):
        self.start(s)
        said = self.c.until("pending", lambda d, m: d)
        self.assertNotIn("netmask", json.dumps(said))      # it would make the controller try SSH
        self.c.adopt = True
        return self.c.until("adoption", lambda d, m: not d and m["cfgversion"] == "1" * 16)

    def test_adoption_config_and_forget(self):
        c = self.c
        with Switch(flash()) as s:
            said = self.adopt(s)
            self.assertEqual((said["mac"], said["default"], said["ip"], said["inform_url"]),
                             ("02:00:00:00:01:05", False, "192.168.0.239", "http://192.168.0.10:8080/inform"))
            self.assertEqual([p["up"] for p in said["port_table"]], [True] * 5)
            self.assertEqual([p["is_uplink"] for p in said["port_table"]], [False, True, False, False, False])
            self.assertGreater(said["port_table"][1]["rx_bytes"], 1000)
            c.queue.append(c.setparam("2222222222222222", system_cfg=system_cfg()))
            c.until("config", lambda d, m: m["cfgversion"] == "2" * 16)
            print("inform:", c.informs[-1][2], "bytes; config:", len(system_cfg()))
            old = c.setparam("3333333333333333")
            c.queue += [c.message("cmd", cmd="set-locate"), old]      # the older one last
            old["server_time_in_utc"] = str(c.clock - 5000)
            c.until("locate", lambda d, m: m["locating"])
            s.wait("old message")
            c.queue += [c.message("cmd", cmd="unset-locate"), c.message("upgrade", url="http://192.168.0.10/x", version="9")]
            c.until("no locate", lambda d, m: not m["locating"])
            s.wait("told to upgrade")
            self.assertEqual(json.loads(s.http("GET", "/status")[1])["unifi"], "connected")
            self.assertNotIn(KEY.hex(), s.log())
            c.queue.append(c.message("reboot", reboot_type="soft"))
            s.wait("Loader start", 2)
            said = c.until("an inform after the restart", lambda d, m: not d and m["uptime"] < 40)
            self.assertEqual(said["cfgversion"], "2" * 16)
            c.queue.append(c.message("setdefault"))
            c.key = None if False else c.key
            said = c.until("being forgotten", lambda d, m: d)
            self.assertTrue(said["default"])

    def test_before_adoption_only_a_key_counts(self):
        c = self.c
        with Switch(flash()) as s:
            self.start(s)
            c.queue += [c.message("reboot"), c.setparam("4444444444444444"), c.message("cmd", cmd="set-locate"), c.setparam("5", "authkey=zz\n")]
            c.until("the queue to empty", lambda d, m: not c.queue, 90)
            said = c.until("one more", lambda d, m: True)
            self.assertEqual((said["default"], said["cfgversion"], said["locating"]), (True, "0123456789abcdef", False))
            self.assertEqual(s.log().count("Loader start"), 1)

    def test_vlans_and_ports(self):
        c = self.c
        a, b, d = ports = [Port(n) for n in (3, 4, 5)]
        self.addCleanup(lambda: [p.s.close() for p in ports])

        def reach(sender, text, vlan=None):
            sender.send(text, vlan)
            return [p.got(text) for p in ports if p is not sender]

        def check():
            self.assertEqual(reach(a, b"from the office"), [30, 30])
            self.assertEqual(reach(b, b"from the lan"), [None, 0])
            self.assertEqual(reach(b, b"tagged", 30), [0, 30])
            self.assertEqual(reach(b, b"unknown", 77), [None, None])
            self.assertEqual(reach(a, b"wrong", 1), [None, None])

        with Switch(flash()) as s:
            self.adopt(s)
            self.assertEqual(reach(a, b"flat"), [0, 0])
            self.assertEqual(reach(a, b"flat tagged", 77), [77, 77])
            c.queue.append(c.setparam("a" * 16, system_cfg=VLANS))
            c.until("VLANs", lambda _, m: m["cfgversion"] == "a" * 16)
            s.wait("the new network works")
            check()
            # A restart keeps them
            self.assertEqual(s.http("POST", "/restart", headers={"X-GS105E": "1"})[0], 200)
            s.wait("network: VLANs 02", 2)
            c.until("an inform", lambda _, m: m["uptime"] < 60)
            check()
            # A port off, and on again
            c.queue.append(c.setparam("b" * 16, system_cfg=VLANS + "switch.port.5.status=disabled\n"))
            said = c.until("port off", lambda _, m: m["cfgversion"] == "b" * 16)
            self.assertEqual([(p["enable"], p["up"]) for p in said["port_table"]], [(True, True)] * 4 + [(False, False)])
            self.assertEqual(reach(b, b"to nobody"), [None, None])
            c.queue.append(c.setparam("c" * 16, system_cfg=VLANS))
            c.until("port on", lambda _, m: m["cfgversion"] == "c" * 16 and m["port_table"][4]["up"])
            check()
            # What cannot be done is not confirmed
            many = VLANS + "".join(f"switch.vlan.{n}.id={100 + n}\nswitch.vlan.{n}.mode=tagged\n" for n in range(3, 40))
            c.queue.append(c.setparam("d" * 16, system_cfg=many))
            s.wait("too many VLANs")
            self.assertEqual(c.until("an inform", lambda _, m: True)["cfgversion"], "c" * 16)
            # Forgotten: a plain switch again
            c.queue.append(c.message("setdefault"))
            c.until("being forgotten", lambda default, m: default)
            self.assertEqual(reach(a, b"flat again"), [0, 0])

    def test_a_config_that_locks_it_out_is_undone(self):
        c = self.c
        for bad in ("switch.vlan.1.port.2.mode=exclude\n", "switch.port.2.status=disabled\n"):
            with self.subTest(bad), Switch(flash()) as s:
                c.key = None
                self.adopt(s)
                c.queue.append(c.setparam("e" * 16, system_cfg=VLANS + bad))
                s.wait("back to the old one", seconds=120)
                self.assertEqual(c.until("an inform", lambda _, m: True, 90)["cfgversion"], "1" * 16)
                self.assertNotIn("the new network works", s.log())

    def test_reset_button(self):
        c = self.c
        with tempfile.TemporaryDirectory() as d:
            press = pathlib.Path(d) / "press"
            os.environ["RTL51_PRESS"] = str(press)
            self.addCleanup(os.environ.pop, "RTL51_PRESS")
            with Switch(flash()) as s:
                self.adopt(s)
                press.write_text("1")
                s.wait("back to the defaults")
                s.wait("dhcp: address", 2)         # still held: it must not go round in circles
                time.sleep(4)
                self.assertEqual(s.log().count("back to the defaults"), 1)
                got = json.loads(s.http("GET", "/status")[1])
                self.assertEqual((got["adopted"], got["controller"]), (False, "192.168.0.1"))
            self.assertNotIn(KEY, s.flash)


if __name__ == "__main__":
    try:
        unittest.main(verbosity=2)
    finally:
        tap.kill()
