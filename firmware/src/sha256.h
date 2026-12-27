// SHA-256, and HMAC with it, one at a time.
#ifndef SHA256_H
#define SHA256_H

#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint8_t block[64];
    uint16_t len;           // so 64 KB at most
} hash_t;

// All of these work on lent.sha (lent.h). A copy of it, put back later, is a hash that is not done yet.
void sha_start(void);
void sha_add(const __xdata uint8_t *data, uint16_t len);
void sha_end(__xdata uint8_t *hash);      // 32 bytes
void hmac(const __xdata uint8_t *key, uint8_t key_len, const __xdata uint8_t *data, uint8_t len, __xdata uint8_t *to);     // a key of 64 bytes at most

void sha_block(__xdata hash_t *hash);     // block.asm: the block is full

#endif
