#!/usr/bin/env python3
"""Compares firmware/src/gcm.c, built for the PC, with the `cryptography` package."""

import ctypes
import os
import pathlib
import subprocess
import tempfile

from cryptography.exceptions import InvalidTag  # noqa: F401  (says early that the package is missing)
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

SRC = pathlib.Path(__file__).resolve().parent.parent / "firmware/src/gcm.c"

with tempfile.TemporaryDirectory() as d:
    subprocess.run(["cc", "-std=c2x", "-Wall", "-Wextra", "-fsanitize=undefined", "-fno-sanitize-recover", "-shared", "-fPIC", SRC, "-o", f"{d}/gcm.so"], check=True)
    lib = ctypes.CDLL(f"{d}/gcm.so")
lib.gcm_open.restype = ctypes.c_bool

for n in [*range(0, 70), 1000, 4096, 16000]:
    key, header, plain = os.urandom(16), os.urandom(40), os.urandom(n)
    want = AESGCM(key).encrypt(header[16:32], plain, header)
    buf = ctypes.create_string_buffer(plain + bytes(16), n + 16)
    lib.gcm_seal(key, header, buf, ctypes.c_uint16(n))
    assert buf.raw == want, n
    assert lib.gcm_open(key, header, buf, ctypes.c_uint16(n)) and buf.raw[:n] == plain, n
    for at in {0, n // 2, n + 15}:
        bad = bytearray(want)
        bad[at] ^= 1
        buf = ctypes.create_string_buffer(bytes(bad), n + 16)
        assert not lib.gcm_open(key, header, buf, ctypes.c_uint16(n)) and buf.raw == bytes(bad), n
print("gcm.c agrees with cryptography")
