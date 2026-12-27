// Random numbers for keys. See docs/adoption.md for where they come from and how good they are.
#ifndef RANDOM_H
#define RANDOM_H

#include <stdint.h>

typedef struct {
    uint8_t pool[32], now[4 + 2 + 2 + 27];
} random_t;

void random_bytes(__xdata uint8_t *to);     // 32 of them; what is given out cannot be worked out from what is kept

#endif
