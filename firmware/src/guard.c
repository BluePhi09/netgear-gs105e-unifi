#include <stdint.h>
#include "guard.h"
#include "hw.h"

#define SLOTS 256
#define STARTED 0x7F
#define HEALTHY 0x00

static __xdata uint8_t slots[SLOTS];
static __xdata uint16_t slot;
static __xdata bool marked;

void guard_start(void)
{
    uint8_t failed = 0;
    flash_read(FLASH_BOOTLOG, slots, SLOTS);
    for (slot = 0; slot < SLOTS && slots[slot] != 0xFF; slot++) {
        if (slots[slot] == STARTED) failed++;
        else failed = 0;
        if (failed > FAILED_STARTS) failed = FAILED_STARTS;
    }
    if (failed >= FAILED_STARTS) {
        put_text("guard: too many failed starts, back to the bootloader\n");
        flash_erase_sector(FLASH_BOOTLOG);
        restart_to_bootloader();
    }
    if (slot == SLOTS) {
        flash_erase_sector(FLASH_BOOTLOG);
        slot = 0;
    }
    flash_program_byte(FLASH_BOOTLOG + slot, STARTED);
    put_text("guard: failed starts before this one ");
    put_hex(failed);
    put_char('\n');
}

void guard_poll(void)
{
    if (marked || uptime < HEALTHY_AFTER) return;
    marked = true;
    flash_program_byte(FLASH_BOOTLOG + slot, HEALTHY);
    put_text("guard: this start is good\n");
}
