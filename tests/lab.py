#!/usr/bin/env python3
"""A real UniFi Network controller in Docker, with the emulated switch on its network, for trying things by hand.

    lab.py up       controller, database, switch; prints the login of https://127.0.0.1:18443
    lab.py switch   the switch again, with the firmware built last (its settings are lost)
    lab.py adopt    presses Adopt and waits
    lab.py plug 3   a computer at port 3, 4 or 5 says hello a few times
    lab.py device   what the controller has stored about the switch
    lab.py log      the switch's serial output
    lab.py down     removes all of it"""

import http.cookiejar
import json
import pathlib
import secrets
import ssl
import subprocess
import sys
import time
import urllib.error
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))
DIR = ROOT / ".cache/lab"
CONTROLLER = "lscr.io/linuxserver/unifi-network-application:10.6.109@sha256:21db65868209269be91392b8a7267a4d868c8dbfac7e46cb64f1a02afdddb385"
MONGO = "mongo:8.0@sha256:409c6c0c62512e19f2b24460e17d5114ed147d555ef4b782d72c902cb816c81c"
PYTHON = "python:3.13-slim"
NET, DB, UNIFI, SWITCH = "gs105e-lab", "gs105e-lab-db", "gs105e-lab-unifi", "gs105e-lab-switch"
BASE = "https://127.0.0.1:18443"
MAC = "02:00:00:00:01:05"


def docker(*args, check=True, text=None):
    r = subprocess.run(["docker", *map(str, args)], capture_output=True, text=True, input=text)
    if check and r.returncode:
        raise SystemExit(f"docker {args[0]}: {r.stderr.strip()[-600:]}")
    return r.stdout + r.stderr


def wait(what, check, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        got = check()
        if got:
            return got
        time.sleep(3)
    raise SystemExit(f"{what}: not within {seconds} s")


class API:
    def __init__(self):
        self.jar = http.cookiejar.CookieJar()
        self.open = urllib.request.build_opener(urllib.request.HTTPSHandler(context=ssl._create_unverified_context()),
                                                urllib.request.HTTPCookieProcessor(self.jar)).open
        self.token = ""

    def __call__(self, path, body=None, method=None):
        request = urllib.request.Request(BASE + path, None if body is None else json.dumps(body).encode(), method=method,
                                         headers={"Content-Type": "application/json", "X-Csrf-Token": self.token})
        try:
            with self.open(request, timeout=30) as r:
                self.token = r.headers.get("X-Csrf-Token") or self.token
                return json.loads(r.read() or b"{}")
        except urllib.error.HTTPError as e:
            return {"error": e.code, "text": e.read()[:400].decode(errors="replace")}
        except (OSError, ValueError) as e:
            return {"error": str(e)}

    def login(self):
        r = self("/api/login", {"username": "lab", "password": (DIR / "password").read_text()})
        if r.get("meta", {}).get("rc") != "ok":
            raise SystemExit(f"login: {r}")
        return self

    def device(self):
        return next((d for d in self("/api/s/default/stat/device").get("data", []) if d["mac"] == MAC), None)


def up():
    DIR.mkdir(parents=True, exist_ok=True)
    root, db, admin = (secrets.token_hex(12) for _ in range(3))
    (DIR / "password").write_text(admin)
    (DIR / "password").chmod(0o600)
    docker("network", "create", NET)
    docker("run", "-d", "--name", DB, "--network", NET, "-e", "MONGO_INITDB_ROOT_USERNAME=root", "-e", f"MONGO_INITDB_ROOT_PASSWORD={root}", MONGO)
    shell = lambda js: docker("exec", "-i", DB, "mongosh", "--quiet", f"mongodb://root:{root}@127.0.0.1/admin", check=False, text=js)  # noqa: E731
    wait("database", lambda: "ok: 1" in shell("db.runCommand({ping:1})\n"), 90)
    time.sleep(4)                 # it restarts once after making its first user
    roles = [{"role": "clusterMonitor", "db": "admin"}, *({"role": "dbOwner", "db": f"unifi{x}"} for x in ("", "_stat", "_audit", "_restore"))]
    wait("database user", lambda: "ok: 1" in shell("db.createUser(%s)\n" % json.dumps({"user": "unifi", "pwd": db, "roles": roles})), 60)
    env = {"PUID": 1000, "PGID": 1000, "TZ": "Etc/UTC", "MONGO_USER": "unifi", "MONGO_PASS": db, "MONGO_HOST": DB, "MONGO_PORT": 27017,
           "MONGO_DBNAME": "unifi", "MONGO_AUTHSOURCE": "admin", "MEM_LIMIT": 2048}
    docker("run", "-d", "--name", UNIFI, "--network", NET, "-p", "127.0.0.1:18443:8443", *(x for k, v in env.items() for x in ("-e", f"{k}={v}")), CONTROLLER)
    api = API()
    wait("controller", lambda: api("/status").get("meta", {}).get("up"), 420)
    shadow = subprocess.run(["openssl", "passwd", "-6", "-stdin"], input=admin, capture_output=True, text=True, check=True).stdout.strip()
    js = """const u = db.getSiblingDB("unifi"); const s = u.site.find({name: {$in: ["super", "default"]}}).toArray(); if (s.length == 2) { const id = new ObjectId(); u.admin.insertOne({_id: id, name: "lab", email: "lab@example.invalid", x_shadow: %s, time_created: Long.fromNumber(Math.floor(Date.now() / 1000)), last_site_name: "default"}); s.forEach(x => u.privilege.insertOne({admin_id: id.toString(), site_id: x._id.toString(), role: "admin", permissions: []})); print("MADE"); }\n"""
    wait("sites", lambda: "MADE\n" in shell(js % json.dumps(shadow)).replace("\r", ""), 180)
    api.login()("/api/cmd/system", {"cmd": "set-installed"})
    api.login()
    switch()
    print(f"{BASE}  user lab, password in {DIR / 'password'}")


def switch():
    from emulator import flash
    docker("rm", "-f", SWITCH, check=False)
    (DIR / "flash.bin").write_bytes(flash() * 2)
    script = ("python3 -u /repo/emulator/tap.py 192.168.0.10/24 4001 4000 & sleep 1; "
              "sleep infinity | RTL51_ONE_HOST=1 /repo/.cache/rtl51-gs105e boot -http 127.0.0.1:8081 -port 2=127.0.0.1:4000,peer=127.0.0.1:4001 "
              + "".join(f"-port {p}=127.0.0.1:40{p}0,peer=127.0.0.1:40{p}1 " for p in (3, 4, 5)) + "/repo/.cache/lab/flash.bin")
    docker("run", "-d", "--name", SWITCH, "--network", f"container:{UNIFI}", "--cap-add", "NET_ADMIN", "--device", "/dev/net/tun",
           "-v", f"{ROOT}:/repo:ro", PYTHON, "sh", "-c", script)
    wait("switch", lambda: "dhcp: address" in log(), 90)
    tell = "import urllib.request as u; print(u.urlopen(u.Request('http://127.0.0.1:8081/controller/192.168.0.10', b'', {'X-GS105E': '1'}), timeout=30).read())"
    print(docker("exec", SWITCH, "python3", "-c", tell).strip())


def log():
    return docker("logs", SWITCH, check=False).replace("\0", "")


def adopt():
    api = API().login()
    wait("pending", api.device, 120)
    print(api("/api/s/default/cmd/devmgr", {"cmd": "adopt", "mac": MAC}))
    last = None
    end = time.monotonic() + 180
    while time.monotonic() < end:
        d = api.device() or {}
        now = (d.get("state"), d.get("adopted"), d.get("cfgversion"), d.get("adoption_completed"))
        if now != last:
            print(time.strftime("%H:%M:%S"), "state, adopted, cfgversion, completed:", now)
            last = now
        if d.get("state") == 1 and d.get("adopted"):
            return
        time.sleep(1)
    print("not connected")


def plug():
    port = int(sys.argv[2])
    say = f"""import socket, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
mac = bytes([2, 0, 0, 0, 9, {port}])
for _ in range(40):
    s.sendto((b"\\xff" * 6 + mac + b"\\x08\\x06\\0\\1\\x08\\0\\6\\4\\0\\1" + mac + bytes([192, 168, 0, 10{port}]) + bytes(6) + bytes([192, 168, 0, 1])).ljust(60, b"\\0"), ("127.0.0.1", 40{port}0))
    time.sleep(2)"""
    docker("exec", "-d", SWITCH, "python3", "-c", say)


def device():
    d = API().login().device() or {}
    print(json.dumps({k: v for k, v in d.items() if "key" not in k and "guest_token" != k}, indent=1))


def down():
    for name in (SWITCH, UNIFI, DB):
        docker("rm", "-f", "-v", name, check=False)
    docker("network", "rm", NET, check=False)


if __name__ == "__main__":
    {"up": up, "switch": switch, "adopt": adopt, "plug": plug, "device": device, "log": lambda: print(log()), "down": down}[sys.argv[1]]()
