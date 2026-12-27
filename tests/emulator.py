#!/usr/bin/env python3
"""Runs the firmware in the emulator, behind the real bootloader, and tries it from outside. `make -C firmware test`.

Needs emulator/setup.sh to have run, and in vendor/ a flash dump (fullflash.bin) and Netgear's GS105Ev2_V1.6.0.25.bin."""

import base64
import http.client
import json
import os
import pathlib
import re
import socket
import subprocess
import sys
import tempfile
import time
import unittest
import uuid

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import image  # noqa: E402

EMULATOR = ROOT / ".cache/rtl51-gs105e"
BUILD = pathlib.Path(os.environ.get("GS105E_BUILD", ROOT / "firmware/build"))
DUMP = (ROOT / "vendor/fullflash.bin").read_bytes()
NETGEAR = (ROOT / "vendor/GS105Ev2_V1.6.0.25.bin").read_bytes()
OURS = (BUILD / "gs105e-unifi.bin").read_bytes()
MAC = bytes.fromhex("020000000105")
BOOTLOG = 0xFA000


class Switch:
    """One run of the emulator. After leaving it, `flash` is what the run left behind."""

    def __init__(self, flash):
        self.flash = bytes(flash)

    def __enter__(self):
        self.dir = tempfile.TemporaryDirectory()
        d = pathlib.Path(self.dir.name)
        # Netgear's code reads above 1 MB (0x1fc000 for the MAC), where the real chip starts over. The emulator has no
        # such chip, so it gets one of 2 MB with everything twice.
        (d / "in.bin").write_bytes(self.flash * 2)
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        self.log_file = open(d / "log", "wb")
        self.process = subprocess.Popen([EMULATOR, "boot", "-turbo", *os.environ.get("RTL51_ARGS", "").split(), "-http", f"127.0.0.1:{self.port}", "-write-flash", d / "out.bin",
                                         *(x for spec in os.environ.get("RTL51_PORT", "").split() for x in ("-port", spec)), d / "in.bin"],
                                        stdin=subprocess.PIPE, stdout=self.log_file, stderr=subprocess.STDOUT)
        return self

    def __exit__(self, *_):
        self.process.send_signal(2)
        self.process.wait(20)
        self.process.stdin.close()
        self.log_file.close()
        out = pathlib.Path(self.dir.name) / "out.bin"
        if out.exists():
            low, high = out.read_bytes()[:image.FLASH_SIZE], out.read_bytes()[image.FLASH_SIZE:]
            # A byte is what was made of either copy
            self.flash = bytes(b if b != old else a for a, b, old in zip(low, high, self.flash))
        self.dir.cleanup()

    def log(self):
        text = (pathlib.Path(self.dir.name) / "log").read_bytes().replace(b"\0", b"").decode("latin-1")
        return re.sub(r"(DHCPC is updated[^\n]*\r?\n)+", r"\1", text)

    def wait(self, text, times=1, seconds=40):
        end = time.monotonic() + seconds
        while self.log().count(text) < times:
            if time.monotonic() > end or self.process.poll() is not None:
                raise AssertionError(f"no {text!r} in:\n{self.log()[-2500:]}")
            time.sleep(0.1)

    def http(self, method, path, body=None, headers=None, timeout=20):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=timeout)
        try:
            c.request(method, path, body, headers or {})
            r = c.getresponse()
            return r.status, r.read()
        finally:
            c.close()

    def up(self):
        self.wait("dhcp: address")
        return self


def flash(update=OURS):
    return image.to_flash(update, DUMP, MAC)


class Firmware(unittest.TestCase):
    def test_starts_and_answers(self):
        with Switch(flash()) as s:
            s.up()
            code, body = s.http("GET", "/status")
            self.assertEqual(code, 200)
            got = json.loads(body)
            self.assertEqual((got["mac"], got["ip"], got["dhcp"], len(got["ports"])), ("02:00:00:00:01:05", "192.168.0.239", True, 5))
            self.assertEqual((got["ports"][0]["up"], got["ports"][0]["speed"], got["ports"][1]["up"]), (True, 1000, False))
            for _ in range(20):
                self.assertEqual(s.http("GET", "/status")[0], 200)
            self.assertGreater(json.loads(s.http("GET", "/status")[1])["ports"][0]["rx"], got["ports"][0]["rx"])
            code, page = s.http("GET", "/")
            self.assertEqual((code, page[:15], page[-9:]), (200, b"<!DOCTYPE html>", b"</script>"))
            self.assertEqual(s.http("GET", "/nothing")[0], 404)
            self.assertEqual(s.http("GET", "/", headers={"Referer": "a" * 2100})[0], 431)
            self.assertEqual(s.http("GET", "/status")[0], 200)
            s.wait("guard: this start is good")
        self.assertEqual(s.flash[BOOTLOG:BOOTLOG + 2], b"\x00\xff")
        with Switch(s.flash) as s:                       # now it has shown that it can be reached
            s.wait("guard: this start is good")

    def test_without_network_it_goes_back_to_the_bootloader(self):
        f = flash()
        for n in range(5):
            with Switch(f) as s:
                s.up()
                time.sleep(25)
                self.assertIn(f"failed starts before this one 0{n}", s.log())
                self.assertNotIn("this start is good", s.log())
            f = s.flash
        with Switch(f) as s:
            s.wait("loader start")
            self.assertIn(b"Loader Mode", s.http("GET", "/login.cgi")[1])

    def test_only_its_own_flash_changes(self):
        before = flash()
        with Switch(before) as s:
            s.up().http("GET", "/status")
            s.wait("guard: this start is good")
        changed = [i for i in range(len(before)) if before[i] != s.flash[i]]
        self.assertEqual(changed[0], BOOTLOG)
        self.assertTrue(all(BOOTLOG + 256 <= i < BOOTLOG + 300 for i in changed[1:]), changed)

    def test_restart_needs_the_header(self):
        with Switch(flash()) as s:
            s.up()
            for path in ("/restart", "/bootloader"):
                self.assertEqual(s.http("POST", path)[0], 403)
                self.assertEqual(s.http("GET", path)[0], 404)
            self.assertEqual(s.http("POST", "/restart", headers={"X-GS105E": "1"})[0], 200)
            s.wait("dhcp: address", 2)
            self.assertEqual(s.http("GET", "/status")[0], 200)

    def test_password(self):
        def login(word, user="admin"):
            return {"Authorization": "Basic " + base64.b64encode(f"{user}:{word}".encode()).decode()}

        def change(word, **headers):
            return s.http("POST", "/password", headers={"X-GS105E": "1", "X-Password": base64.b64encode(word.encode()).decode(), **headers})[0]

        long = "ä:" * 10 + "+/"                                       # 32 bytes
        with Switch(flash()) as s:
            s.up()
            self.assertFalse(json.loads(s.http("GET", "/status")[1])["password"])
            self.assertEqual(s.http("POST", "/password")[0], 403)
            self.assertEqual(change("x" * 33), 400)
            self.assertEqual(change(long), 200)
            for path in ("/", "/status", "/nothing"):
                self.assertEqual(s.http("GET", path)[0], 401)
            self.assertEqual(change("mine"), 401)
            self.assertEqual(s.http("POST", "/bootloader", headers={"X-GS105E": "1"})[0], 401)
            self.assertEqual(s.http("GET", "/status", headers=login(long))[0], 200)
            for wrong in (long[:-1], long + "x", "", "x" * 200):
                self.assertEqual(s.http("GET", "/status", headers=login(wrong))[0], 401)
                time.sleep(2.5)
            s.http("GET", "/status", headers=login("no"))
            self.assertEqual(s.http("GET", "/status", headers=login(long))[0], 401)     # too soon after a wrong one
            time.sleep(3.5)
            self.assertEqual(s.http("POST", "/restart", headers={"X-GS105E": "1", **login(long)})[0], 200)
            s.wait("dhcp: address", 2)
            self.assertEqual(s.http("GET", "/status")[0], 401)
            got = json.loads(s.http("GET", "/status", headers=login(long, ""))[1])
            self.assertTrue(got["password"])
            self.assertEqual(change("", **login(long)), 200)
            self.assertEqual(s.http("GET", "/status")[0], 200)
            self.assertEqual(change("again"), 200)
            self.assertEqual(s.http("POST", "/defaults", headers={"X-GS105E": "1", **login("again")})[0], 200)
            s.wait("dhcp: address", 3)
            self.assertEqual(s.http("GET", "/status")[0], 200)

    def test_failed_starts_lead_to_the_bootloader(self):
        f = bytearray(flash())
        f[BOOTLOG:BOOTLOG + 6] = b"\x00" + b"\x7f" * 5
        with Switch(f) as s:
            s.wait("loader start")
            self.assertIn("too many failed starts", s.log())
            self.assertIn(b"Loader Mode", s.http("GET", "/login.cgi")[1])

    def test_a_good_start_forgives_failed_ones(self):
        f = bytearray(flash())
        f[BOOTLOG:BOOTLOG + 9] = b"\x7f" * 4 + b"\x00" + b"\x7f" * 4
        with Switch(f) as s:
            s.up()
            self.assertIn("failed starts before this one 04", s.log())

    def test_full_start_log(self):
        f = bytearray(flash())
        f[BOOTLOG:BOOTLOG + 256] = bytes(256)
        with Switch(f) as s:
            s.up().http("GET", "/status")
            s.wait("guard: this start is good")
        self.assertEqual(s.flash[BOOTLOG:BOOTLOG + 256], b"\x00" + b"\xff" * 255)

    def upload(self, s, data):
        """As the form on the bootloader's own page sends a file."""
        mark = uuid.uuid4().hex
        head = f'--{mark}\r\nContent-Disposition: form-data; name="fileField"; filename="fw.bin"\r\nContent-Type: application/octet-stream\r\n\r\n'
        body = head.encode() + data + f"\r\n--{mark}--\r\n".encode()
        return s.http("POST", "/httpupg.cgi?cmd=fw_upgrade", body, {"Content-Type": f"multipart/form-data; boundary={mark}"}, 240)

    def test_there_and_back_through_the_bootloader(self):
        """Ours, then Netgear's through the bootloader's page: the way back for somebody who has had enough."""
        with Switch(flash()) as s:
            s.up()
            self.assertEqual(s.http("POST", "/bootloader", headers={"X-GS105E": "1"})[0], 200)
            s.wait("loader start")
            s.wait("MAC:02.00.00.00.01.05")
            self.assertIn("Loader warm start", s.log())
            page = s.http("GET", "/httpupg.cgi")[1]
            self.assertTrue(re.search(rb"httpupg\.cgi\?cmd=fw_upgrade", page))
            self.assertEqual(self.upload(s, NETGEAR)[0], 200)
            s.wait("sal_upnp_config_restore", seconds=120)
            self.assertIn(b"NETGEAR GS105Ev2", s.http("GET", "/login.cgi")[1])
        self.assertEqual(image.problems(s.flash), [])
        self.assertEqual(s.flash[:0x1002], DUMP[:0x1002])


    def test_a_look_at_the_bootloader(self):
        """Without an upload the way back is a restart, and nothing is lost."""
        with Switch(flash()) as s:
            s.up()
            self.assertEqual(s.http("POST", "/controller/192.168.0.77", headers={"X-GS105E": "1"})[0], 200)
            s.wait("guard: this start is good")
            self.assertEqual(s.http("POST", "/bootloader", headers={"X-GS105E": "1"})[0], 200)
            s.wait("MAC:02.00.00.00.01.05")
            self.assertIn(b"Loader Mode", s.http("GET", "/login.cgi")[1])
        self.assertEqual(image.problems(s.flash), [])
        with Switch(s.flash) as s:                       # switched off and on
            s.up()
            self.assertEqual(json.loads(s.http("GET", "/status")[1])["controller"], "192.168.0.77")
            self.assertEqual(s.http("POST", "/bootloader", headers={"X-GS105E": "1"})[0], 200)
            s.wait("MAC:02.00.00.00.01.05")
            self.assertEqual(s.http("POST", "/reboot.cgi", "", {"Content-Type": "application/x-www-form-urlencoded"})[0], 200)      # its own button
            s.wait("dhcp: address", 2)
            self.assertEqual(json.loads(s.http("GET", "/status")[1])["controller"], "192.168.0.77")
            # And an update of this firmware keeps the settings
            self.assertEqual(s.http("POST", "/bootloader", headers={"X-GS105E": "1"})[0], 200)
            s.wait("MAC:02.00.00.00.01.05", 2)
            self.assertEqual(self.upload(s, OURS)[0], 200)
            s.wait("dhcp: address", 3, 120)
            self.assertEqual(json.loads(s.http("GET", "/status")[1])["controller"], "192.168.0.77")

    def test_installing_it_through_the_bootloader(self):
        """From Netgear's firmware, with its bootloader told to stay, to ours."""
        f = bytearray(flash(NETGEAR))
        f[0x1D008:0x1D00C] = bytes(4)
        with Switch(f) as s:
            s.wait("loader start")
            s.wait("MAC:02.00.00.00.01.05")
            self.assertEqual(self.upload(s, OURS)[0], 200)
            s.wait("dhcp: address", seconds=120)
            self.assertEqual(json.loads(s.http("GET", "/status")[1])["mac"], "02:00:00:00:01:05")
            s.wait("guard: this start is good")
        self.assertEqual(image.problems(s.flash), [])
        self.assertEqual(s.flash[:0x1002], DUMP[:0x1002])


class Slices(unittest.TestCase):
    """The same with packets of 200 bytes at most, so an answer takes many."""

    def test_long_answers(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(["make", "-C", ROOT / "firmware", f"B={d}", "EXTRA=-DMSS=200"], check=True, stdout=subprocess.DEVNULL)
            small = (pathlib.Path(d) / "gs105e-unifi.bin").read_bytes()
        with Switch(flash()) as s:
            want = s.up().http("GET", "/")[1]
        with Switch(flash(small)) as s:
            s.up()
            for _ in range(5):
                self.assertEqual(s.http("GET", "/")[1], want)


if __name__ == "__main__":
    unittest.main(verbosity=2)
