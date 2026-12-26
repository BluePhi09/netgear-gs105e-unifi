// Writes text into a buffer; what does not fit is left out and `out_full` set.
#ifndef TEXT_H
#define TEXT_H

#include <stdbool.h>
#include <stdint.h>

extern __xdata uint8_t *__xdata out;
extern __xdata bool out_full;
void out_start(__xdata uint8_t *to, uint16_t size);
void out_char(char c);
void out_text(const char *s);
void out_number(uint32_t v);
void out_big(const __xdata uint16_t *v);      // 64 bits, lowest word first
void out_hex(uint8_t v);
void out_mac(const __xdata uint8_t *mac);
void out_ip(const __xdata uint8_t *ip);

bool parse_ip(const __xdata uint8_t *s, __xdata uint8_t *ip);           // up to the first character that is not of it
bool parse_hex(const __xdata uint8_t *s, __xdata uint8_t *to, uint8_t bytes);

#endif
