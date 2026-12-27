# gs105e-unifi

Firmware for the Netgear GS105Ev2 that a UniFi controller adopts as a USW Flex Mini.

**It runs on one real switch**, a GS105Ev2 marked VB: installed through Netgear's bootloader, it has its address, its
page and its password, and updates itself the same way. No controller has adopted the real switch yet, and nothing
behind its ports has been tried. In the emulator UniFi Network 10.6.109 adopts it and manages it. `docs/hardware.md`
lists what the real switch has shown and what it still has to.

## What it does

Everything the controller offers for a USW Flex Mini, and tagged VLANs for each port on top:

- networks (up to 32), native VLAN and tagged VLANs of a port, management VLAN
- port off, speed and duplex, flow control, isolation, egress limit, storm control, one mirror
- traffic, errors, link, and the devices at each port (64 at most, 16 of them at the uplink)
- fixed address or DHCP, name, lights off, locate, restart, forget; LLDP both ways

A config that cuts it off from the controller is undone after 150 seconds. The controller then shows the switch as
"Getting ready" until the setting is changed. It is tried again after 10 minutes, then 20, up to 21 hours.

Not there: spanning tree and IGMP snooping (a Flex Mini has neither), firmware updates from UniFi (they would be
Ubiquiti's; the command is ignored), adoption over SSH, HTTPS. Jumbo frames always pass, whatever the
controller says.

## The switch without a controller

It looks for its controller at the address the DHCP server names (option 43), then under the name `unifi`, then in its
own network, then at the gateway. In its own network it takes who asks for UniFi devices on UDP port 10001, as UniFi OS
Server does every ten seconds, and asks for a controller itself, which by its code a UniFi console answers when it is set
to be discoverable. A Network application without UniFi OS does neither: it needs option 43, the name, or the page. The page at its own address sets another one. The page also shows the ports, restarts the switch, and leads
to Netgear's bootloader, where an update or Netgear's own firmware can be uploaded. Without an upload, switching off and
on leads back, with everything as it was. The bootloader takes over the switch's address, but answers only computers in
the same network: it knows no way through a router.

**The password is the last six characters of the serial number on the label**, with any user name, until you set
another on the page. It is sent, and kept in the switch, unencrypted. The switch never sends the serial number anywhere.
A switch that has none in its flash asks for no password.

To change anything, open the page by the switch's IP address. Under a name it only shows: a name can belong to somebody
else who has pointed it at your switch.

The reset button:

- held until all lights come on, 5 seconds, and let go before 15: forgets everything, controller, VLANs, ports, address
  and password
- held for 15 seconds: leads to Netgear's bootloader and forgets nothing

## Building

    emulator/setup.sh               builds the emulator
    make -C firmware                builds firmware/build/gs105e-unifi.bin
    make -C firmware emulate        runs it on http://127.0.0.1:8080
    make -C firmware test           all tests
    python3 tests/lab.py up         a real controller in Docker, with the emulated switch

`toolchain/bin/sdcc` is SDCC 4.6.0 with the patches in RTLPlayground's `sdcc/` directory; plain 4.6.0 was not tried. And
`vendor/` needs three files that are not in the repository: Netgear's `GS105Ev2_V1.6.0.25.bin`, a flash dump
`fullflash.bin`, and `GS105Ev2_loader_V1.4.0.5-VB.bin` from Netgear's 1.5.0.4 download. The tests run behind both
bootloaders: the dump's, and that one.
