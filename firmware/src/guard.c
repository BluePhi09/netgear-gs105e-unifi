#include <stdint.h>
#include <string.h>
#include "sfr.h"      // before net.h
#include "guard.h"
#include "hw.h"
#include "net.h"

#define SLOTS 256
#define STARTED 0x7F
#define HEALTHY 0x00

static __xdata uint8_t slots[SLOTS];
static __xdata uint16_t slot;
static __xdata bool marked, connected, proven;
__xdata uint8_t start_number[4];

// Behind the slots: which build has had a connection. A build is known by the checksums in its header, so two that
// call themselves the same are still two. Then how often the sector was erased, which with the slot numbers the starts.
#define BUILD 12
#define PROVEN (FLASH_BOOTLOG + SLOTS)
#define ERASES (PROVEN + 16)
static __xdata uint8_t build[BUILD];

static void fresh_log(bool with_proof)
{
    uint8_t i;
    flash_erase_sector(FLASH_BOOTLOG);
    slot = 0;
    for (i = 3; i--;)
        if (++start_number[i]) break;
    for (i = 0; i < 3; i++) flash_program_byte(ERASES + i, start_number[i]);
    if (with_proof)
        for (i = 0; i < BUILD; i++) flash_program_byte(PROVEN + i, build[i]);
}

void guard_start(void)
{
    uint8_t failed = 0;
    flash_read(FLASH_HEADER + 4, build, BUILD);
    flash_read(PROVEN, slots, BUILD);
    proven = !memcmp(slots, build, BUILD);
    flash_read(ERASES, start_number, 3);
    flash_read(FLASH_BOOTLOG, slots, SLOTS);
    for (slot = 0; slot < SLOTS && slots[slot] != 0xFF; slot++) {
        if (slots[slot] == STARTED) failed++;
        else failed = 0;
        if (failed > FAILED_STARTS) failed = FAILED_STARTS;
    }
    if (failed >= FAILED_STARTS) {
        put_text("guard: too many failed starts, back to the bootloader\n");
        // They are forgiven only when the bootloader is sure to stay: losing power in between must not give this
        // firmware five more starts. What is uploaded next begins with none.
        if (spoil_header()) flash_program_byte(FLASH_BOOTLOG + slot - 1, HEALTHY);
        restart_to_bootloader();
    }
    if (slot == SLOTS) fresh_log(proven);
    start_number[3] = slot;
    if (!flash_program_byte(FLASH_BOOTLOG + slot, STARTED)) put_text("guard: this start could not be noted\n");
    entropy[0] = TL0;                    // the flash takes a little longer or shorter each time
    put_text("guard: failed starts before this one ");
    put_hex(failed);
    put_char('\n');
}

void guard_connected(void) { connected = true; }

void guard_poll(void)
{
    if (marked || uptime < HEALTHY_AFTER || !(proven || connected)) return;
    marked = true;
    if (!proven) {
        fresh_log(true);
        start_number[3] = 0;             // the next start finds this slot taken, and has another number
    }
    if (!flash_program_byte(FLASH_BOOTLOG + slot, HEALTHY)) put_text("guard: could not be noted: ");
    put_text("guard: this start is good\n");
}
