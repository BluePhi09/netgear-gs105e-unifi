// GET /probe in a build with EXTRA=-DPROBE: what the real chip does where the emulator can only guess. Timer and clock,
// and what the flash holds where the MAC address is looked for.
#include "sfr.h"
#include "guard.h"
#include "hw.h"
#include "text.h"

#ifdef PROBE

__sfr __at(0x8E) CLOCK_CONTROL;
__sfr __at(0xC8) TIMER2_CONTROL;
__sfr __at(0xCA) TIMER2_RELOAD_L;
__sfr __at(0xCB) TIMER2_RELOAD_H;

static uint16_t timer(void)
{
    uint8_t h, l;
    do {
        h = TH0;
        l = TL0;
    } while (h != TH0);
    return (uint16_t)h << 8 | l;
}

static void value(const char *name, uint16_t v)
{
    out_char(' ');
    out_text(name);
    out_char('=');
    out_hex(v >> 8);
    out_hex(v);
}

static void big(const char *name, uint32_t v)
{
    value(name, v >> 16);
    out_hex(v >> 8);
    out_hex(v);
}

void probe_out(void)
{
    static __xdata uint8_t bytes[28];
    uint16_t a, b, n;
    uint8_t i, k;
    out_text("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nsfr:");
    value("tmod", TMOD);
    value("tcon", TCON);
    value("clock", CLOCK_CONTROL);
    value("pcon", PCON);
    value("scon", SCON);
    value("ie", IE);
    value("t2con", TIMER2_CONTROL);
    value("t2reload", (uint16_t)TIMER2_RELOAD_H << 8 | TIMER2_RELOAD_L);
    out_text("\nreg:");
    value("1336", reg_read(0x1336));
    reg_write(0x13C2, 0x0249);
    value("1300", reg_read(0x1300));
    reg_write(0x13C2, 0);

    out_text("\ntotals:");
    big("counts", probe_counts);
    big("polls", probe_polls);
    value("ticks", ticks);
    big("uptime", uptime);
    value("timer", timer());

    TF0 = 0;
    i = TF0;
    n = 0;
    while (!TF0 && ++n) {}
    out_text("\ntf0:");
    value("after_clear", i);
    value("loops_until_set", n);

    out_text("\nuart byte:");
    for (k = 0; k < 3; k++) {
        n = 0;
        TI = 0;
        TF0 = 0;
        a = timer();
        SBUF = 'U';
        while (!TI && ++n) {}
        b = timer();
        value("counts", b - a);
        value("loops", n);
        value("tf0", TF0);
    }

    a = timer();
    for (n = 1000; n; n--) {
        __asm
            nop
            nop
            nop
            nop
        __endasm;
    }
    b = timer();
    out_text("\n1000 loops:");
    value("counts", b - a);

    for (k = 0; k < 2; k++) {
        flash_read(k ? 0x1FC000UL : 0x0FC000UL, bytes, sizeof bytes);
        out_text(k ? "\nflash 1fc000:" : "\nflash 0fc000:");
        for (i = 0; i < sizeof bytes; i++) {
            out_char(' ');
            out_hex(bytes[i]);
        }
    }
    out_text("\nstart number:");
    for (i = 0; i < 4; i++) out_hex(start_number[i]);
    out_char('\n');
}
#endif
