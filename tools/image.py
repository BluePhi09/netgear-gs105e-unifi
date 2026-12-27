#!/usr/bin/env python3
"""GS105Ev2 firmware images: check, seal and lay out in flash.

  image.py check  FILE...                        verify update images or 1 MB flash dumps
  image.py build  FIRMWARE.ihx OUT               make an update image of what the linker wrote
  image.py seal   IN OUT                         recompute both checksums of an update image
  image.py flash  UPDATE DUMP OUT [--mac MAC]    put an update image into a flash dump, keeping its bootloader

See docs/image-format.md.
"""

import argparse
import struct
import sys

HEADER = 20
MAGIC, RESERVED = 0x21436587, 0x332255FF
COMMON_LEN, BANK3_LEN = 0x2FFE, 0x1000      # code 0x1000..0x3ffd, and the first 4 KB of bank 3
SECOND = HEADER + COMMON_LEN + BANK3_LEN    # where the update image repeats its header
FLASH_SIZE = 0x100000
FLASH_COMMON, FLASH_BANK3, FLASH_BODY, FLASH_MAC = 0x1002, 0x1C000, 0x1D000, 0xFC000
BODY_LIMIT = 0xF8000                        # this firmware's settings and start log; the MAC and Netgear's settings are above it
COMMON_AT, COMMON_END = 0x1000, 0x3FFE      # code addresses
BANK3_AT, HOLE_AT = 0x34000, 0x35000        # with the bank's number in front; the repeated header sits in the hole
BANKS = (3, 4)                              # each has 0x4000..0xffff, and in the flash they follow each other
BANK_LEN = 0xC000


def split(update):
    """(header, common, bank3, body) of an update image; body starts with the repeated header."""
    if len(update) < SECOND + HEADER:
        raise ValueError("too short for an update image")
    return update[:HEADER], update[HEADER:HEADER + COMMON_LEN], update[HEADER + COMMON_LEN:SECOND], update[SECOND:]


def split_flash(dump):
    if len(dump) != FLASH_SIZE:
        raise ValueError(f"a flash dump has {FLASH_SIZE} bytes, this has {len(dump)}")
    header = dump[FLASH_BODY:FLASH_BODY + HEADER]
    length = struct.unpack(">I", header[4:8])[0]
    end = FLASH_BODY + length - COMMON_LEN - BANK3_LEN
    if not FLASH_BODY + HEADER <= end <= FLASH_SIZE:
        raise ValueError(f"impossible length 0x{length:x} in the header")
    return header, dump[FLASH_COMMON:FLASH_COMMON + COMMON_LEN], dump[FLASH_BANK3:FLASH_BANK3 + BANK3_LEN], dump[FLASH_BODY:end]


def payload_sum(common, bank3, body):
    # The repeated header counts as erased flash.
    return (sum(common) + sum(bank3) + 0xFF * HEADER + sum(body[HEADER:])) & 0xFFFFFFFF


def make_header(length, payload):
    head = struct.pack(">II", MAGIC, length)
    tail = struct.pack(">II", payload, RESERVED)
    return head + struct.pack(">I", sum(head) + sum(tail)) + tail


def seal(update):
    _, common, bank3, body = split(update)
    header = make_header(len(update) - HEADER, payload_sum(common, bank3, body))
    return header + common + bank3 + header + body[HEADER:]


def read_ihx(text):
    """{address: byte} of an Intel hex file."""
    out, base = {}, 0
    for n, line in enumerate(text.split(), 1):
        raw = bytes.fromhex(line[1:]) if line.startswith(":") else b""
        if len(raw) < 5 or len(raw) != raw[0] + 5 or sum(raw) & 0xFF:
            raise ValueError(f"line {n} is not Intel hex")
        if raw[3] == 1:
            break
        if raw[3] == 4:
            base = (raw[4] << 8 | raw[5]) << 16
            continue
        if raw[3] != 0:
            raise ValueError(f"line {n}: record type {raw[3]}")
        at = base | raw[1] << 8 | raw[2]
        for i, byte in enumerate(raw[4:-1]):
            if at + i in out:
                raise ValueError(f"two things at code address 0x{at + i:04x}")
            out[at + i] = byte
    return out


def build(code):
    """An update image of {code address: byte}."""
    for at in code:
        if not (COMMON_AT <= at < COMMON_END or (at >> 16 in BANKS and at & 0xFFFF >= 0x4000 and not HOLE_AT <= at < HOLE_AT + HEADER)):
            raise ValueError(f"something is at code address 0x{at:04x}, where no code can be")
    # The bootloader jumps to 0x1000, and its timer interrupt calls 0x100B: a jump to something that only returns
    tick = code.get(COMMON_AT + 12, 0) << 8 | code.get(COMMON_AT + 13, 0)
    if code.get(COMMON_AT) != 0x02 or code.get(COMMON_AT + 11) != 0x02 or code.get(tick) != 0x22:
        raise ValueError("no jump at 0x1000, or none at 0x100b to a lone return")
    common = bytes(code.get(a, 0xFF) for a in range(COMMON_AT, COMMON_END))
    banks = bytes(code.get(bank << 16 | a, 0xFF) for bank in BANKS for a in range(0x4000, 0x10000))
    last = max(code)
    end = (BANKS.index(last >> 16) * BANK_LEN + (last & 0xFFFF) - 0x4000 + 1) if last >= BANK3_AT else 0
    return seal(bytes(HEADER) + common + banks[:max(end, BANK3_LEN + HEADER)])


def problems(data):
    """What is wrong with an update image or a flash dump, in words."""
    dump = len(data) == FLASH_SIZE and data[:4] != struct.pack(">I", MAGIC)
    header, common, bank3, body = split_flash(data) if dump else split(data)
    magic, length, _, payload, reserved = struct.unpack(">5I", header)
    out = []
    if (magic, reserved) != (MAGIC, RESERVED):
        out.append(f"magic {magic:08x}/{reserved:08x}")
    if not dump and length != len(data) - HEADER:
        out.append(f"length 0x{length:x}, the file has 0x{len(data) - HEADER:x}")
    if header != make_header(length, payload):
        out.append("header checksum")
    if not dump and FLASH_BODY + len(body) > BODY_LIMIT:
        out.append(f"too long: it would reach this firmware's settings at 0x{BODY_LIMIT:x}")
    if body[:HEADER] != header:
        out.append("repeated header differs")
    if payload != payload_sum(common, bank3, body):
        out.append("payload checksum")
    return out


def to_flash(update, dump, mac=None):
    bad = problems(update)
    if bad:
        raise ValueError("update image: " + ", ".join(bad))
    if len(dump) != FLASH_SIZE:
        raise ValueError("not a 1 MB flash dump")
    _, common, bank3, body = split(update)
    if FLASH_BODY + len(body) > BODY_LIMIT:
        raise ValueError(f"image ends at 0x{FLASH_BODY + len(body):x}, past 0x{BODY_LIMIT:x}")
    out = bytearray(dump)
    out[FLASH_COMMON:FLASH_COMMON + COMMON_LEN] = common
    out[FLASH_BANK3:FLASH_BANK3 + BANK3_LEN] = bank3
    out[FLASH_BODY:BODY_LIMIT] = body.ljust(BODY_LIMIT - FLASH_BODY, b"\xff")
    if mac:
        out[FLASH_MAC:FLASH_MAC + 6] = mac
    return bytes(out)


def mac_address(text):
    mac = bytes.fromhex(text.replace(":", "").replace("-", ""))
    if len(mac) != 6 or mac[0] & 1:
        raise argparse.ArgumentTypeError("not a unicast MAC address")
    return mac


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("check").add_argument("files", nargs="+")
    s = sub.add_parser("build")
    s.add_argument("input")
    s.add_argument("output")
    s = sub.add_parser("seal")
    s.add_argument("input")
    s.add_argument("output")
    s = sub.add_parser("flash")
    s.add_argument("update")
    s.add_argument("dump")
    s.add_argument("output")
    s.add_argument("--mac", type=mac_address)
    a = p.parse_args()
    try:
        if a.cmd == "check":
            failed = False
            for path in a.files:
                bad = problems(read(path))
                failed |= bool(bad)
                print(f"{path}: {'BAD: ' + ', '.join(bad) if bad else 'ok'}")
            return int(failed)
        if a.cmd == "build":
            code = read_ihx(read(a.input).decode("ascii"))
            write(a.output, build(code))
            used = lambda start, end: f"{sum(start <= at < end for at in code)} of {end - start}"  # noqa: E731
            print(f"{a.output}: common code {used(COMMON_AT, COMMON_END)}, bank 3 {used(BANK3_AT, HOLE_AT)} and "
                  f"{used(HOLE_AT + HEADER, 0x40000)}, bank 4 {used(0x44000, 0x50000)} bytes")
        elif a.cmd == "seal":
            write(a.output, seal(read(a.input)))
        else:
            write(a.output, to_flash(read(a.update), read(a.dump), a.mac))
    except (OSError, ValueError) as exc:
        print(f"image.py: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
