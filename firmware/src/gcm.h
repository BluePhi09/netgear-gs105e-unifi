// AES-128-GCM in place, as UniFi's inform packets use it: a 16-byte IV and the packet's header as associated data.
#ifndef GCM_H
#define GCM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __SDCC
#include "hw.h"
#include "net.h"
#define XDATA __xdata
#define CODE __code
#else                       // tests/crypto.py builds it for the PC
#define XDATA
#define CODE
#define time_poll()
#define net_poll()
#endif

#define GCM_TAG 16

// The associated data is 40 bytes with the IV at 16. `data` is `len` bytes; the tag goes behind them.
void gcm_seal(const XDATA uint8_t *key, const XDATA uint8_t *header, XDATA uint8_t *data, uint16_t len);
// Here the tag is behind the `len` bytes. When it is wrong, false, and the data is left encrypted.
bool gcm_open(const XDATA uint8_t *key, const XDATA uint8_t *header, XDATA uint8_t *data, uint16_t len);

#endif
