// What only a switch without a controller needs: tls.c's memory, and that of its arithmetic. It lies behind the part of
// inform.c's buffer that is enough before the adoption, and is gone when settings.adopted is set.
#ifndef LENT_H
#define LENT_H

#include "inform.h"
#include "p256.h"
#include "random.h"
#include "sha256.h"
#include "tls.h"

typedef struct {
    p256_t p256;
    hash_t sha;
    random_t random;
    tls_t tls;
} lent_t;

#ifdef __SDCC
#define lent (*(__xdata lent_t *)(inform_buffer + INFORM_FIRST))
_Static_assert(sizeof(lent_t) <= INFORM_SIZE - INFORM_FIRST, "does not fit behind the inform");
#else
extern lent_t lent;
#endif

#endif
