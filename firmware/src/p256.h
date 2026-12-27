// The elliptic curve P-256: points times numbers, and ECDSA. It takes seconds, so it goes in steps of about 2 ms.
//
// How long it takes depends on the numbers. They are used once each, and most of it is done before anybody asks.
#ifndef P256_H
#define P256_H

#include <stdbool.h>
#include <stdint.h>

// Points are 64 bytes, x and y with the highest byte first, as TLS has them. Numbers have the lowest byte first; they are
// not reduced, so 1 to n - 1 is what may be given.
typedef struct {
    uint8_t table[16][96];             // 1 to 15 times the point; [0] is not used
    uint8_t reg[7][32];
    uint8_t number[32];
    uint8_t point[64];                 // the result
    uint8_t wide[33], rest[32];
    const __code uint8_t *program;
    __xdata uint8_t *other;
    uint8_t left, phase, turn, pause;
    bool nothing;
} p256_t;

bool p256_number_ok(const __xdata uint8_t *number);                       // is it 1 to n - 1?
bool p256_start(const __xdata uint8_t *number, const __xdata uint8_t *point);   // null: the curve's own point. False: not on the curve
bool p256_step(void);                  // true when p256.point is there

// Modulo n, the number of points. The inverse is of use to number_sign() only: it is off by a factor.
void number_invert_start(const __xdata uint8_t *number);
bool number_invert_step(__xdata uint8_t *inverse);                        // true when it is there
// `r` is made from the point that is the secret number `k` times the curve's own; `inverse` is that of `k`.
void number_from_point(__xdata uint8_t *r, const __xdata uint8_t *point);
void number_sign(__xdata uint8_t *s, const __xdata uint8_t *hash, const __xdata uint8_t *key, const __xdata uint8_t *r, const __xdata uint8_t *inverse);

// field.asm: two operands, and the result
void field_a(const __xdata uint8_t *number);
void field_b(const __xdata uint8_t *number);
void field_multiply(void);
void field_add(void);
void field_subtract(void);
void field_out(__xdata uint8_t *number);

#endif
