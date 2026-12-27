#include <string.h>
#include "sfr.h"      // before net.h
#include "guard.h"
#include "hw.h"
#include "lent.h"
#include "net.h"
#include "random.h"

#define pool lent.random.pool
#define now lent.random.now

static void half(uint8_t which, __xdata uint8_t *to)
{
    now[0] = which;
    sha_start();
    sha_add(pool, 32);
    sha_add(now, 1);
    sha_end(to);
}

void random_bytes(__xdata uint8_t *to)
{
    memcpy(now, &uptime, 4);
    memcpy(now + 4, &ticks, 2);
    now[6] = TL0;
    now[7] = TH0;
    flash_read(FLASH_MAC, now + 8, 27);      // the serial number too, which is on the label only
    sha_start();
    sha_add(pool, 32);
    sha_add(entropy, 8);                     // when packets came: the only part nobody can know
    sha_add(start_number, 4);                // and this makes it another one after every start
    sha_add(now, sizeof now);
    sha_end(pool);
    half(1, to);
    half(2, pool);
}
