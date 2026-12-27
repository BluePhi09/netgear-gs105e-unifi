# What only the real switch can show

The emulator models forwarding, VLANs, mirroring, isolation, the address table, link and flash. The rest of what the
firmware writes to the chip is only checked for the right value in the right register.

| What | Where it comes from | How to see it on the switch |
|---|---|---|
| The ports come up with these start values | Netgear's writes, `docs/startup.md` | a link at each port |
| Its own frames lose their VLAN tag inside a VLAN | the emulator; if the chip leaves it on, `net_poll()` takes it off | ping it after adopting |
| Only one VLAN reaches the processor | the VLAN table's bit 7 | no answer from another VLAN |
| Egress limit, 8 kbit/s steps at `0x038C` | Realtek's driver for the RTL8367C | iperf3 with a limit of 50 Mbit/s |
| Storm control in frames, meters 12 to 31 | register numbers from Realtek's driver, meters as Netgear uses them | a broadcast flood with a limit of 100 |
| Forced 10 and 100 Mbit/s | standard PHY registers | the link speed at the other end |
| Flow control | the pause bits in what the port offers | `ethtool` at the other end |
| The mirror port shows copies only | bit 11 of `0x121C`, Realtek's driver | tcpdump there: no broadcasts of others |
| Lights by force, `0x1B08` and `0x1B0A` | Realtek's driver; 2 is off, 3 is on | locate |
| LLDP leaves by one port, without a VLAN tag | the chip's `0x8899` tag, as Linux uses it for this chip family | tcpdump at two ports |
| LLDP packets reach the processor | `0x080E` | the topology in UniFi |
| Error counters | names from Linux's driver for this chip family | rarely: they count damaged frames |
| Coming back from the bootloader without an upload | the emulator; Netgear's firmware enters it the same way | the page's last button, then switch off and on |
| The reset button | Netgear's firmware reads pin 1 | hold it for 5 seconds |

## Two kinds of GS105Ev2

Netgear's page shows the bootloader version; one that ends in `-VB` is the second kind. The two have different
bootloaders, and Netgear's firmware tells them apart by the chip's number in register `0x1300`: it sets up `0x6367`,
`0x0276` and `0x0597` in one way, and everything else in another. This firmware does it the first way only, and goes back
to the bootloader on any other number. The switch it was written for says `V1.4.0.5-VB`.

Both bootloaders take their address for the upload page from the registers `0x1723` to `0x1728` when the firmware hands
over to them: IP, netmask, gateway. The `-VB` one has no other source then, and sits at 0.0.0.0 without them. Started
with a spoiled header or by ESC instead, both say `Get information IP and MAC form flash` and are at 192.168.0.239 in the
emulator, with a DHCP server or without. Which address the real switch's flash gives them is not known: try the one it
had under Netgear's firmware, then 192.168.0.239.

## First installation

1. Connect a serial adapter first (3.3 V, 38400 8N1, only ground, RX and TX), and see the bootloader's text when the
   switch is plugged in. ESC in its first second must stop it at `loader start`. That is the way in when all else fails,
   so it is tried before anything is changed.
2. Keep Netgear's 1.6.0.25 image at hand, and a backup of its settings.
3. Connect one computer and nothing else, in the same network as the switch. In Netgear's page: Firmware, Enter Loader
   Mode. The bootloader keeps the address and shows its own page there, which takes the image without a login.
4. Look at the serial text, link, ping and page. If there is no network at all, three ways lead back to the bootloader's
   upload page:
   - hold the reset button for 15 seconds: at the address the switch had, else 192.168.0.239
   - switch it off and on five times, so the sixth start finds five that failed. A start fails when it ends within 20
     seconds, or when this build has never had a connection. The address is the one from the flash, see above.
   - ESC on the serial line, with the same address.
5. If neither the page nor the bootloader answers, only a flash programmer helps.
6. Then adopt it, and only then connect the rest.

The firmware writes only what is its own: `flash_program_byte()` and `flash_erase_sector()` refuse everything but its
settings, its start log and the checksum in its header. The tests look at the whole flash after every run.

## Seen on the real switch, with Netgear's firmware

- Enter Loader Mode: the bootloader answered at the switch's address from the same network, and not through a router.
- Its page took Netgear's 1.6.0.25 as `POST /httpupg.cgi?cmd=fw_upgrade`, a form with the file as `fileField`, the same
  request the tests send. 26 seconds later the new firmware ran.
- The serial number is in the flash behind the MAC address, at `0xFC006`, up to 21 characters: Netgear's firmware reads
  it there, and its page showed the one on the label.
