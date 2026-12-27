#include "hw.h"
#include "sfr.h"

__xdata uint16_t ticks;
__xdata uint32_t uptime;
static __xdata uint8_t subsecond;

// --- switch registers ---

uint16_t reg_read(uint16_t reg)
{
    uint8_t guard = 0;
    REG_ADDR_H = reg >> 8;
    REG_ADDR_L = reg;
    REG_GO = 1;
    while (REG_BUSY && ++guard) {}
    return (uint16_t)REG_IN_H << 8 | REG_IN_L;
}

void reg_write(uint16_t reg, uint16_t value)
{
    uint8_t guard = 0;
    REG_ADDR_H = reg >> 8;
    REG_ADDR_L = reg;
    REG_OUT_H = value >> 8;
    REG_OUT_L = value;
    REG_GO = 3;
    while (REG_BUSY && ++guard) {}
}

void reg_set(uint16_t reg, uint16_t bits) { reg_write(reg, reg_read(reg) | bits); }
void reg_clear(uint16_t reg, uint16_t bits) { reg_write(reg, reg_read(reg) & ~bits); }

// --- serial line, at the speed the bootloader set (38400) ---

static void put_char_raw(char c)
{
    uint16_t guard = 0;
    TI = 0;
    SBUF = c;
    while (!TI && ++guard) time_poll();
}

void put_char(char c)
{
    if (c == '\n') put_char_raw('\r');
    put_char_raw(c);
}

void put_text(const char *s)
{
    while (*s) put_char(*s++);
}

void put_hex(uint8_t v)
{
    put_char("0123456789abcdef"[v >> 4]);
    put_char("0123456789abcdef"[v & 15]);
}

// --- time ---

void time_start(void)
{
    TR0 = 0;
    TMOD = (TMOD & 0xF0) | 1;    // timer 0: 16 bits
    TH0 = TL0 = 0;
    TF0 = 0;
    TR0 = 1;
}

void time_poll(void)
{
    if (!TF0) return;
    TF0 = 0;
    ticks++;
    if (++subsecond < TICKS_PER_SECOND) return;
    subsecond = 0;
    uptime++;
}

// --- flash ---

#define CMD_PROGRAM 0x02
#define CMD_STATUS 0x05
#define CMD_WRITE_ENABLE 0x06
#define CMD_ERASE_SECTOR 0x20
#define CMD_READ_DUAL 0xBB

static void flash_go(void)
{
    FL_GO = 1;
    while (FL_BUSY) {}
}

static void flash_address(uint32_t at)
{
    FL_ADDR2 = at >> 16;
    FL_ADDR1 = at >> 8;
    FL_ADDR0 = at;
}

// Between these two no code may run from the banked area: the chip cannot fetch it.
static void flash_take(void)
{
    while (FL_BUSY) {}
    FL_MODE = 0;
    FL_DUMMY = 0;
}

static void flash_release(void)
{
    while (FL_BUSY) {}
    FL_MODE = 0x18;
    FL_CMD_READ = CMD_READ_DUAL;
    FL_DUMMY = 4;
}

static uint8_t flash_status(void)
{
    FL_CONF = 0x11;
    FL_CMD_READ = CMD_STATUS;
    flash_go();
    return FL_DATA0;
}

// An erase takes up to 400 ms.
static bool flash_wait(void)
{
    uint8_t outer = 0;
    uint16_t inner;
    do {
        inner = 0;
        do {
            if (!(flash_status() & 1)) return true;
        } while (++inner);
    } while (++outer < 40);
    return false;
}

static bool flash_enable(void)
{
    if (!flash_wait()) return false;
    FL_CONF = 0x18;
    FL_CMD = CMD_WRITE_ENABLE;
    flash_go();
    return flash_status() & 2;
}

void flash_read(uint32_t from, __xdata uint8_t *to, uint16_t len)
{
    flash_take();
    flash_wait();
    flash_release();
    while (len) {
        flash_address(from);
        FL_CONF = 4;
        flash_go();
        *to++ = FL_DATA0;
        if (!--len) break;
        *to++ = FL_DATA1;
        if (!--len) break;
        *to++ = FL_DATA2;
        if (!--len) break;
        *to++ = FL_DATA3;
        len--;
        from += 4;
    }
}

bool flash_program_byte(uint32_t at, uint8_t value)
{
    bool ok;
    if (at < FLASH_HEADER) return false;     // the bootloader is down there
    flash_take();
    ok = flash_enable();
    if (ok) {
        FL_CONF = 8 | 1;
        FL_CMD = CMD_PROGRAM;
        flash_address(at);
        FL_DATA0 = value;
        flash_go();
        ok = flash_wait();
    }
    flash_release();
    return ok;
}

bool flash_erase_sector(uint32_t at)
{
    bool ok;
    if (at < FLASH_SETTINGS || at > FLASH_BOOTLOG || at & (FLASH_SECTOR - 1)) return false;   // this firmware's own
    flash_take();
    ok = flash_enable();
    if (ok) {
        FL_CONF = 8;
        FL_CMD = CMD_ERASE_SECTOR;
        flash_address(at);
        flash_go();
        ok = flash_wait();
    }
    flash_release();
    return ok;
}

// --- restart ---

void restart(void)
{
    reg_write(0x1322, 1);
    for (;;) {}
}

// As Netgear's firmware enters its "loader mode". The bootloader looks for these four values when it starts, and stays if
// they are there. A restart of the chip clears them, so this is a jump.
void visit_bootloader(void)
{
    put_text("to the bootloader, until the next restart\n");
    reg_write(0x172E, 0x5555);
    reg_write(0x172F, 0x1234);
    reg_write(0x1730, 0x5678);
    reg_write(0x1731, 0xAAAA);
    reg_write(0x1336, 0x0071);
    __asm
        clr _EA
        mov _PSW, #0
        ljmp 0x0000
    __endasm;
}

void restart_to_bootloader(void)
{
    flash_program_byte(FLASH_HEADER + 8, 0);      // the header checksum, whatever it is
    flash_program_byte(FLASH_HEADER + 9, 0);
    flash_program_byte(FLASH_HEADER + 10, 0);
    flash_program_byte(FLASH_HEADER + 11, 0);
    restart();
}
