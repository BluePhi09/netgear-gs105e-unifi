// AES-128-GCM in place, for UniFi's inform packets (inform.c) and TLS records (tls.c).
#ifndef GCM_H
#define GCM_H

#include <stdbool.h>
#include <stdint.h>

#define GCM_TAG 16

// Before each of the two below. `iv` is 12 or 16 bytes, `header` what is only protected by the tag.
void gcm_start(const __xdata uint8_t *key, const __xdata uint8_t *iv, uint8_t iv_len, const __xdata uint8_t *header, uint8_t len);
void gcm_seal(__xdata uint8_t *data, uint16_t len);      // the tag goes behind it
bool gcm_open(__xdata uint8_t *data, uint16_t len);      // the tag is behind it; when it is wrong, false, and the data is left encrypted

#endif
