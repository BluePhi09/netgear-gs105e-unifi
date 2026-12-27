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

## First installation

1. Keep a copy of the switch's own flash if it can be read, and Netgear's 1.6.0.25 image at hand.
2. Connect one computer and nothing else. Install through Netgear's own page.
3. Look at link, ping and page. If there is no network at all, two ways lead back to the bootloader's upload page, at
   192.168.0.239 or the address DHCP gives it: hold the reset button for 15 seconds, or switch it off and on six times.
   The second one works until this version has once had a connection; after that only starts that fail within 20 seconds
   count.
4. If neither the page nor the bootloader answers, only a serial adapter (3.3 V, 38400 baud) or a flash programmer helps.
5. Then adopt it, and only then connect the rest.

The bootloader itself is never written: `flash_program_byte()` and `flash_erase_sector()` refuse its addresses.
