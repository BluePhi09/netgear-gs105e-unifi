// How a UniFi controller adopts a device that has announced itself (discover.c): it connects to port 22, speaks TLS, and
// says in one JSON object which key to use from now on and where to report.
//
// This is the server's side of TLS 1.2 with one cipher suite, ECDHE-ECDSA-AES128-GCM-SHA256 on the curve P-256, one
// connection at a time, and nothing kept for a next one. What can be calculated without the other side is, before anybody
// is told that there is a switch.
#ifndef TLS_H
#define TLS_H

#include <stdbool.h>
#include <stdint.h>
#include "sha256.h"

#define TLS_IN 3400            // the longest record; the controller's ClientHello has about 1600 bytes
#define TLS_OUT 520
#define TLS_TEXT 1440          // what the controller says in the end has about 500

typedef struct {
    uint8_t state, making;
    uint8_t in[TLS_IN], out[TLS_OUT];
    uint16_t in_len, out_len;
    uint32_t deadline;
    bool failed;               // too much came in
    // For the certificate, and as long as this switch runs
    uint8_t key[32], certificate[272];
    uint16_t certificate_len;
    // For one connection each, made beforehand
    uint8_t secret[32], share[64], nonce_inverse[32], nonce_r[32], s[32];
    // Of this connection
    uint8_t client_random[32], server_random[32];
    hash_t transcript;         // a hash of all that was said in the handshake
    uint8_t master[48], keys[40];
    uint8_t read_count, write_count;
    bool extended;             // the master secret is made from all that was said, RFC 7627
    uint8_t work[32 + 96], hash[32], hmac[32];
    uint8_t nonce[12], header[13];     // of a record
    uint16_t text_len;
} tls_t;

extern __xdata bool tls_ready;     // a connection can be taken: only then may the switch be announced
extern __xdata bool tls_busy;      // the controller is speaking; the informs wait for it
void tls_poll(void) __banked;
void tls_open(void) __banked;      // net.c: somebody has connected
void tls_data(const __xdata uint8_t *data, uint16_t len) __banked;

#endif
