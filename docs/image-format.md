# The GS105Ev2's firmware image

Read from Netgear's 1.6.0.15 and 1.6.0.25 and from a public flash dump of another GS105Ev2 with bootloader 1.4.0.5
([libc0607/Realtek_switch_hacking](https://github.com/libc0607/Realtek_switch_hacking)). Uploading images built this way was
tried on one real switch, marked VB; the rest was seen in the emulator.

## Update image

| Offset | Length | What | Goes to flash |
|---|---|---|---|
| `0x0000` | 20 | header | |
| `0x0014` | `0x2ffe` | common code, addresses `0x1000` to `0x3ffd` | `0x01002` |
| `0x3012` | `0x1000` | bank 3, addresses `0x4000` to `0x4fff` | `0x1c000` |
| `0x4012` | rest | the header again, then the rest of bank 3 and the banks after it | `0x1d000` |

The header is five 32-bit numbers, high byte first:

| | |
|---|---|
| magic | `0x21436587` |
| length | of the file, without its first 20 bytes |
| header checksum | sum of the other 16 header bytes |
| payload checksum | sum of all bytes after the header; the 20 bytes of the repeated header count as `0xff` each |
| reserved | `0x332255ff` |

There is no signature. `tools/image.py check` verifies both checksums.

## Flash, 1 MB

A switch marked VB has 2 MB: its MAC address and serial number are at `0x1fc000`, which on 1 MB is the same as `0xfc000`.

| Address | What |
|---|---|
| `0x00000` | `00 40`, the 16 KB that the chip loads into its code memory; address *n* is at *n* + 2 |
| `0x00002` to `0x01001` | bootloader, common part |
| `0x01002` to `0x03fff` | firmware, common part. **It begins two bytes into a sector that also holds the bootloader's last two bytes** |
| `0x04000` to `0x1bfff` | bootloader, banks 1 and 2 |
| `0x1c000` | firmware, from bank 3 on |
| `0xfc000` | MAC address, and from `0xfc006` the serial number as text |

Code address `0x4000` to `0xffff` shows bank *b* (register `0x96`) from flash `0x4000 + (b - 1) * 0xc000`.

This firmware has two banks: bank 3 from `0x1c000` on, with the repeated header at its address `0x5000`, and bank 4 from
`0x28000` on. Its own data begins at `0xf8000`. A call from one bank to the other goes through `__sdcc_banked_call` in
`start.asm`; the linker's addresses have the bank's number in front, as in `0x44000`.

## What the bootloader does

Seen in the emulator with a changed text in Netgear's firmware:

- Checksums right: it starts the firmware at `0x1000`.
- Checksums wrong: it says `PayLoad Chksum Error` and serves a page for uploading firmware at 192.168.0.239.
- `5555 1234 5678 AAAA` in the chip's registers `0x172E` to `0x1731`: it says `Loader warm start` and serves the same page.
  Netgear's firmware writes them for "Enter Loader Mode", sets `0x1336` to `0x71`, and jumps to address 0; so does ours.
  Nothing in the bootloader clears them. A chip restart does so in the emulator, and must on the real chip, or its own
  restart after an upload would end in the bootloader again.
  It takes IP address, netmask and gateway from `0x1723` to `0x1728`, two bytes in each.
- ESC on the serial line (57600 8N1) while it counts down leads to the same page. Tried in the emulator only.
- Its timer interrupt calls code address `0x100B` unless bit 0 of its byte `0x20` is set, which looks like "I am serving
  my page": Netgear's firmware has its own timer routine there, ours a lone `ret`. `tools/image.py` refuses to build an image without it.
