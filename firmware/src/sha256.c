#include <string.h>
#include "hw.h"
#include "lent.h"

#define sha lent.sha

static const __code uint32_t start[8] = {0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19};
void sha_start(void)
{
    memcpy(sha.state, start, 32);
    sha.len = 0;
}

static void add(uint8_t c)
{
    sha.block[(sha.len & 63) ^ 3] = c;       // so its words are the right way round for this processor
    if (++sha.len & 63) return;
    sha_block(&sha);
    time_poll();
}

void sha_add(const __xdata uint8_t *data, uint16_t len)
{
    while (len--) add(*data++);
}

static void put_state(__xdata uint8_t *hash)
{
    uint8_t i;
    for (i = 0; i < 32; i++) hash[i] = ((__xdata uint8_t *)sha.state)[i ^ 3];
}

void sha_end(__xdata uint8_t *hash)
{
    uint16_t len = sha.len;       // the standard wants it in bits, in 8 bytes
    uint8_t i;
    add(0x80);
    while ((sha.len & 63) != 56) add(0);
    for (i = 0; i < 5; i++) add(0);
    add(len >> 13);
    add((uint8_t)(len >> 5));
    add((uint8_t)(len << 3));
    put_state(hash);
}

static void add_key(const __xdata uint8_t *key, uint8_t key_len, uint8_t with)
{
    uint8_t i;
    sha_start();
    for (i = 0; i < 64; i++) add(i < key_len ? key[i] ^ with : with);
}

void hmac(const __xdata uint8_t *key, uint8_t key_len, const __xdata uint8_t *data, uint8_t len, __xdata uint8_t *to)
{
    static __xdata uint8_t inner[32];
    add_key(key, key_len, 0x36);
    sha_add(data, len);
    sha_end(inner);
    add_key(key, key_len, 0x5C);
    sha_add(inner, 32);
    sha_end(to);
}
