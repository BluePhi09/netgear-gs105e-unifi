// The chip: registers, serial line, time, flash. This module is in common code, which runs from RAM inside the chip, so
// it keeps running while the flash is written.
#ifndef HW_H
#define HW_H

#include <stdbool.h>
#include <stdint.h>

#define PORTS 5
#define TICKS_PER_SECOND 79    // timer 0 at 62.5 MHz / 12 is once round every 12.58 ms

uint16_t reg_read(uint16_t reg);
void reg_write(uint16_t reg, uint16_t value);
void reg_set(uint16_t reg, uint16_t bits);
void reg_clear(uint16_t reg, uint16_t bits);

void put_char(char c);
void put_text(const char *s);
void put_hex(uint8_t v);

extern __xdata uint16_t ticks;       // wraps after 13 minutes
extern __xdata uint32_t uptime;      // seconds
void time_start(void);
void time_poll(void);                // call at least every 12 ms, or time runs slow
#ifdef PROBE                         // a build that tells what the real chip does: see probe.c
extern __xdata uint32_t probe_counts, probe_polls;
#endif

#define FLASH_HEADER 0x1D000UL       // this firmware's header; the bootloader checks it
#define FLASH_SECTOR 0x1000
#define FLASH_SETTINGS 0xF8000UL     // two sectors
#define FLASH_BOOTLOG 0xFA000UL
// Netgear's firmware reads the MAC address here. The switches marked VB have 2 MB of flash; on one with 1 MB the
// address wraps around to 0xFC000, where the dump of such a switch has it.
#define FLASH_MAC 0x1FC000UL
void flash_read(uint32_t from, __xdata uint8_t *to, uint16_t len);
// Both refuse what is not this firmware's own: its settings and start log, and the checksum of its header.
bool flash_program_byte(uint32_t at, uint8_t value);   // can only turn ones into zeros
bool flash_erase_sector(uint32_t at);                  // 4 KB

void restart(void);
// The bootloader offers its upload page until the next restart, which leads back here. `address` is the one it is to
// use: IP, netmask and gateway, 12 bytes; null for 192.168.0.239.
void visit_bootloader(const __xdata uint8_t *address);
// For good: spoils this firmware's header, so the bootloader stays until an upload, at the address it reads from
// Netgear's part of the flash; 192.168.0.239 in the emulator.
void restart_to_bootloader(void);
bool spoil_header(void);            // the first half of it; false: the flash did not take it

#endif
