#include "text.h"

__xdata uint8_t *__xdata out;
__xdata bool out_full;
static __xdata uint16_t room;

void out_start(__xdata uint8_t *to, uint16_t size)
{
    out = to;
    room = size;
    out_full = false;
}

void out_char(char c)
{
    if (!room) {
        out_full = true;
        return;
    }
    *out++ = c;
    room--;
}

void out_text(const char *s)
{
    while (*s) out_char(*s++);
}

void out_big(const __xdata uint16_t *v)
{
    static __xdata uint16_t left[4];
    static __xdata char digits[20];
    uint8_t n = 0, i;
    uint16_t rest;
    for (i = 0; i < 4; i++) left[i] = v[i];
    do {
        rest = 0;
        for (i = 4; i--;) {
            uint32_t part = (uint32_t)rest << 16 | left[i];
            left[i] = part / 10;
            rest = part % 10;
        }
        digits[n++] = '0' + (uint8_t)rest;
    } while (left[0] | left[1] | left[2] | left[3]);
    while (n) out_char(digits[--n]);
}

void out_number(uint32_t v)
{
    static __xdata uint16_t words[4];
    words[0] = v;
    words[1] = v >> 16;
    out_big(words);
}

void out_hex(uint8_t v)
{
    out_char("0123456789abcdef"[v >> 4]);
    out_char("0123456789abcdef"[v & 15]);
}

void out_mac(const __xdata uint8_t *mac)
{
    uint8_t i;
    for (i = 0; i < 6; i++) {
        if (i) out_char(':');
        out_hex(mac[i]);
    }
}

void out_ip(const __xdata uint8_t *ip)
{
    uint8_t i;
    for (i = 0; i < 4; i++) {
        if (i) out_char('.');
        out_number(ip[i]);
    }
}

bool parse_ip(const __xdata uint8_t *s, __xdata uint8_t *ip)
{
    static __xdata uint8_t got[4];
    uint8_t i, n;
    uint16_t v;
    for (i = 0; i < 4; i++) {
        if (i && *s++ != '.') return false;
        v = 0;
        for (n = 0; *s >= '0' && *s <= '9'; n++) {
            v = v * 10 + (*s++ - '0');
            if (v > 255) return false;
        }
        if (!n) return false;
        got[i] = v;
    }
    for (i = 0; i < 4; i++) ip[i] = got[i];
    return true;
}

bool parse_hex(const __xdata uint8_t *s, __xdata uint8_t *to, uint8_t bytes)
{
    uint8_t v = 0, i, c;
    for (i = 0; i < bytes << 1; i++) {
        c = *s++;
        if (c >= '0' && c <= '9') c -= '0';
        else if ((c | 32) >= 'a' && (c | 32) <= 'f') c = (c | 32) - ('a' - 10);
        else return false;
        v = v << 4 | c;
        if (i & 1) *to++ = v;
    }
    return true;
}
