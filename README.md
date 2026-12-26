# gs105e-unifi

Firmware for the Netgear GS105Ev2 that a UniFi controller adopts as a USW Flex Mini.

**Never run on a real switch.** In the emulator it starts behind Netgear's bootloader, is adopted by UniFi Network
10.6.109 and reports link, speed and traffic. It confirms settings from UniFi, VLANs and disabled ports included,
**without applying them**. Its web page has no login.

    emulator/setup.sh               builds the emulator
    make -C firmware                builds firmware/build/gs105e-unifi.bin
    make -C firmware emulate        runs it on http://127.0.0.1:8080
    make -C firmware test           all tests
    python3 tests/lab.py up         a real controller in Docker, with the emulated switch

`toolchain/bin/sdcc` is SDCC 4.6.0 with the patches in RTLPlayground's `sdcc/` directory; plain 4.6.0 was not tried. And `vendor/` needs `GS105Ev2_V1.6.0.25.bin` and a flash dump,
`fullflash.bin`; neither is in the repository. See `docs/` for the image format and what is known of the chip.
