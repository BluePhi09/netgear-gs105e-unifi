# gs105e-unifi

Replacement firmware that turns a **Netgear GS105Ev2** into a switch your **UniFi** controller adopts and manages like a
USW Flex Mini. No bridge, no container, no cloud: the switch speaks UniFi's protocol itself.

> [!WARNING]
> **Experimental, and you can brick your switch.** So far this runs on a single real switch. There is no warranty of any
> kind. If neither the firmware nor Netgear's bootloader answers, only a serial adapter or a flash programmer helps.

## Status

| | |
|---|---|
| Installing, updating, DHCP, web page | works on a real switch |
| Finding and being adopted by UniFi OS Server | works on a real switch |
| VLANs, port settings, mirror, lights, reset button | tested in an emulator only |
| **Known problem:** removing the switch in UniFi | on the real switch, it went silent and had to be unplugged once. Being looked into; VLAN changes may be affected as well |

The emulator tests cover both known bootloaders, a stand-in controller, lost and damaged packets, and settings that lock
the switch out. Adoption and management were also tried there with UniFi Network 10.6.109.
[docs/hardware.md](docs/hardware.md) lists what the real switch has shown and what it still has to.

## Features

- Up to 32 networks; native and tagged VLANs for each port; management VLAN
- Port off, speed and duplex, flow control, isolation, egress limit, storm control, one mirror port
- Traffic, errors, link state, and the devices at each port (up to 64, 16 of them at the uplink)
- DHCP or a fixed address, name, lights off, locate, restart, forget; LLDP in both directions
- A config that cuts the switch off from its controller is undone after 150 seconds
- A small web page with port state, controller address, password, and a way back to Netgear's firmware

Not supported: spanning tree and IGMP snooping (a Flex Mini has neither), firmware updates from UniFi (the command is
ignored), adoption over SSH, HTTPS. Jumbo frames always pass, whatever the controller says.

## Is my switch supported?

It has to be a **GS105Ev2**. Other models, also similar ones such as the GS105E v1 or GS108E, are not supported.

There are two kinds with different bootloaders. Netgear's page shows the bootloader version. This firmware was only run
on the kind whose version ends in `-VB` (`V1.4.0.5-VB`). On a chip it does not know it goes back to the bootloader.

## Installing

There is no ready-made image; [build it](#building) first.

1. Download Netgear's own firmware 1.6.0.25 and save a backup of your settings, so you can go back.
2. Connect one computer and nothing else, in the same network as the switch.
3. In Netgear's page: *Firmware* → *Enter Loader Mode*. The bootloader's page appears at the same address. It is reachable
   only from the same network, not through a router.
4. Upload `firmware/build/gs105e-unifi.bin`.
5. The switch asks for an address by DHCP. Without a DHCP server it is at `192.168.0.239`.

Read [docs/hardware.md](docs/hardware.md#first-installation) before you start: it lists the ways back if something fails.

**Updating** and **going back to Netgear's firmware** work the same way: the button *Install other firmware* on the
switch's page leads to the bootloader. Without an upload, switching off and on leads back to where you were.

## Adoption

With **UniFi OS Server** on the same network the switch finds the controller itself, usually within a minute, and
appears in UniFi as *USW Flex Mini*. It looks in this order:

1. an address set on the switch's page
2. the address the DHCP server names (option 43)
3. the name `unifi`
4. whoever asks for UniFi devices on the same network (UDP port 10001), as UniFi OS Server does every ten seconds
5. the gateway

A self-hosted Network application without UniFi OS does not announce itself: use one of the first three.

## The switch's page

**The password is the last six characters of the serial number on the label**, with any user name, until you set another.
A switch without a serial number in its flash asks for no password.

The page has no HTTPS: the password is sent, and kept in the switch, unencrypted. Keep the switch in a network you trust.
To change anything, open the page by the switch's IP address, not by a name.

The reset button:

| Hold it for | |
|---|---|
| 5 seconds, until all lights come on | forgets everything: controller, VLANs, ports, address, password |
| 15 seconds | leads to Netgear's bootloader and forgets nothing |

## Building

You need Linux, Git, Python 3, make, and SDCC 4.6.0 with a few patches. RTLPlayground has a script that builds that
compiler:

    git clone https://github.com/RTLPlayground/firmware.git /tmp/rtlplayground
    /tmp/rtlplayground/sdcc/build.sh "$PWD/toolchain"

    make -C firmware                builds firmware/build/gs105e-unifi.bin

An SDCC in another place can be given with `make SDCC=...`; one without the patches was not tried.

For the emulator and the tests you also need Go and Python's `cryptography`:

    emulator/setup.sh               builds the emulator
    make -C firmware emulate        runs the firmware on http://127.0.0.1:8080
    make -C firmware test           all tests, about 13 minutes
    python3 tests/lab.py up         a real controller in Docker, with the emulated switch

These also need three files in `vendor/` that are Netgear's and therefore not in this repository:

- `GS105Ev2_V1.6.0.25.bin`, from Netgear's download page
- `GS105Ev2_loader_V1.4.0.5-VB.bin`, from Netgear's 1.5.0.4 download
- `fullflash.bin`, the flash dump in [libc0607/Realtek_switch_hacking](https://github.com/libc0607/Realtek_switch_hacking)

## How it is put together

| | |
|---|---|
| `firmware/src/` | the firmware, C for the 8051 inside the switch chip (RTL8367N) |
| `tools/image.py` | builds and checks update images |
| `emulator/` | support for this switch in the [rtl51](https://github.com/brennoo/rtl51) emulator |
| `tests/` | the tests, and a lab with a real controller |
| [docs/image-format.md](docs/image-format.md) | update image, flash layout, bootloader |
| [docs/startup.md](docs/startup.md) | how the chip is set up |
| [docs/hardware.md](docs/hardware.md) | what a real switch showed, first installation, ways back |
| [docs/compiler.md](docs/compiler.md) | compiler problems and how they are avoided |

Reports from other switches are welcome, above all with the other bootloader. Please leave out serial number, MAC address
and passwords.

## Credits and trademarks

This builds on the work of [RTLPlayground](https://github.com/RTLPlayground/firmware),
[rtl51](https://github.com/brennoo/rtl51) and
[Realtek_switch_hacking](https://github.com/libc0607/Realtek_switch_hacking). See
[THIRD-PARTY.md](THIRD-PARTY.md) for the licences of what was taken over.

Not affiliated with or endorsed by Netgear or Ubiquiti. Netgear, UniFi and Ubiquiti are trademarks of their owners.
