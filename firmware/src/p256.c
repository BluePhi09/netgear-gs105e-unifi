#include <string.h>
#include "hw.h"
#include "lent.h"

#define p lent.p256

// Numbers have their lowest byte first. field_multiply() and number_multiply() divide by 2^256; numbers times that factor,
// whose products have it again, are "in Montgomery's form".
static const __code uint8_t prime[32] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00,
                                       0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF};
static const __code uint8_t order[32] = {0x51, 0x25, 0x63, 0xFC, 0xC2, 0xCA, 0xB9, 0xF3, 0x84, 0x9E, 0x17, 0xA7, 0xAD, 0xFA, 0xE6, 0xBC,
                                       0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF};
#define ORDER_INVERSE 0x4F          // -1 / order modulo 256
// 2^512 modulo each of them: a product with it is in Montgomery's form
static const __code uint8_t prime_form[32] = {0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFB, 0xFF, 0xFF, 0xFF,
                                            0xFE, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFD, 0xFF, 0xFF, 0xFF, 0x04, 0x00, 0x00, 0x00};
static const __code uint8_t order_form[32] = {0xA2, 0xEE, 0x79, 0xBE, 0x95, 0x4C, 0x24, 0x83, 0xA6, 0x6F, 0xBD, 0x49, 0x9C, 0x79, 0x99, 0x46,
                                            0x59, 0xEC, 0x6B, 0x2B, 0x39, 0xB2, 0x45, 0x28, 0x20, 0x56, 0xD9, 0xF3, 0x94, 0x2D, 0xE1, 0x66};
// 1 and the curve's b, in that form already
static const __code uint8_t one[32] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
                                     0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFE, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00};
static const __code uint8_t curve_b[32] = {0xDF, 0xBD, 0xC4, 0x29, 0x62, 0xDF, 0x9C, 0xD8, 0x90, 0x30, 0x84, 0x78, 0xCD, 0x05, 0xF0, 0xAC,
                                         0xD6, 0x2E, 0x21, 0xF7, 0xAB, 0x20, 0xA2, 0xE5, 0x34, 0x48, 0x87, 0x04, 0x1D, 0x06, 0x30, 0xDC};
static const __code uint8_t generator[64] = {
    0x6B, 0x17, 0xD1, 0xF2, 0xE1, 0x2C, 0x42, 0x47, 0xF8, 0xBC, 0xE6, 0xE5, 0x63, 0xA4, 0x40, 0xF2,
    0x77, 0x03, 0x7D, 0x81, 0x2D, 0xEB, 0x33, 0xA0, 0xF4, 0xA1, 0x39, 0x45, 0xD8, 0x98, 0xC2, 0x96,
    0x4F, 0xE3, 0x42, 0xE2, 0xFE, 0x1A, 0x7F, 0x9B, 0x8E, 0xE7, 0xEB, 0x4A, 0x7C, 0x0F, 0x9E, 0x16,
    0x2B, 0xCE, 0x33, 0x57, 0x6B, 0x31, 0x5E, 0xCE, 0xCB, 0xB6, 0x40, 0x68, 0x37, 0xBF, 0x51, 0xF5};

#define rest p.rest

// rest = number - modulus; true if that is not below zero
static bool subtract(const __xdata uint8_t *number, const __code uint8_t *modulus)
{
    uint8_t i, borrow = 0;
    for (i = 0; i < 32; i++) {
        uint16_t v = (uint16_t)number[i] - modulus[i] - borrow;
        rest[i] = v;
        borrow = v >> 8 ? 1 : 0;
    }
    return !borrow;
}

static void reduce(__xdata uint8_t *number, const __code uint8_t *modulus)
{
    if (subtract(number, modulus)) memcpy(number, rest, 32);
}

static bool zero(const __xdata uint8_t *number)
{
    uint8_t i, any = 0;
    for (i = 0; i < 32; i++) any |= number[i];
    return !any;
}

static void turn_round(__xdata uint8_t *to, const uint8_t *from)
{
    uint8_t i;
    for (i = 0; i < 32; i++) to[i] = from[31 - i];
}

// --- calculations as lists of what to do with eleven registers ---

enum { X, Y, Z, A, B, C, D, OX, OY, OZ };                   // the last three: the other point, in the table
enum { MULTIPLY = 0, ADD = 16, SUBTRACT = 32 };
#define DO(to, a, what, b) what | to, a << 4 | b

// A point is (X / Z^2, Y / Z^3).
static const __code uint8_t doubling[] = {
    DO(A, Z, MULTIPLY, Z), DO(B, Y, MULTIPLY, Y), DO(Z, Y, MULTIPLY, Z), DO(Z, Z, ADD, Z),
    DO(C, X, MULTIPLY, B), DO(D, X, SUBTRACT, A), DO(A, X, ADD, A), DO(A, D, MULTIPLY, A), DO(D, A, ADD, A), DO(A, D, ADD, A),
    DO(C, C, ADD, C), DO(C, C, ADD, C), DO(X, A, MULTIPLY, A), DO(X, X, SUBTRACT, C), DO(X, X, SUBTRACT, C),
    DO(B, B, MULTIPLY, B), DO(B, B, ADD, B), DO(B, B, ADD, B), DO(B, B, ADD, B),
    DO(C, C, SUBTRACT, X), DO(C, A, MULTIPLY, C), DO(Y, C, SUBTRACT, B),
};
// Not for two equal points or a point and its opposite. Those cannot meet here: what is there is 16 times a number that
// is not 0, what comes to it at most 15 times the point, and together they stay below n.
static const __code uint8_t adding[] = {
    DO(A, Z, MULTIPLY, Z), DO(B, OZ, MULTIPLY, OZ), DO(X, X, MULTIPLY, B), DO(C, OX, MULTIPLY, A),
    DO(B, OZ, MULTIPLY, B), DO(Y, Y, MULTIPLY, B), DO(A, Z, MULTIPLY, A), DO(A, OY, MULTIPLY, A),
    DO(C, C, SUBTRACT, X), DO(A, A, SUBTRACT, Y), DO(Z, Z, MULTIPLY, OZ), DO(Z, Z, MULTIPLY, C),
    DO(B, C, MULTIPLY, C), DO(C, C, MULTIPLY, B), DO(B, X, MULTIPLY, B),
    DO(X, A, MULTIPLY, A), DO(X, X, SUBTRACT, C), DO(X, X, SUBTRACT, B), DO(X, X, SUBTRACT, B),
    DO(B, B, SUBTRACT, X), DO(B, A, MULTIPLY, B), DO(C, Y, MULTIPLY, C), DO(Y, B, SUBTRACT, C),
};
static const __code uint8_t power[] = {DO(A, A, MULTIPLY, A), DO(A, A, MULTIPLY, Z)};
// With 1 / Z in A, and 1, not in Montgomery's form, in D
static const __code uint8_t leaving[] = {
    DO(B, A, MULTIPLY, A), DO(X, X, MULTIPLY, B), DO(B, A, MULTIPLY, B), DO(Y, Y, MULTIPLY, B),
    DO(X, X, MULTIPLY, D), DO(Y, Y, MULTIPLY, D),
};
// With the form's factor in D and b in C: a point comes in, and A is 0 if y^2 = x^3 - 3x + b
static const __code uint8_t entering[] = {
    DO(X, X, MULTIPLY, D), DO(Y, Y, MULTIPLY, D), DO(A, X, MULTIPLY, X), DO(A, A, MULTIPLY, X),
    DO(A, A, SUBTRACT, X), DO(A, A, SUBTRACT, X), DO(A, A, SUBTRACT, X), DO(A, A, ADD, C),
    DO(B, Y, MULTIPLY, Y), DO(A, A, SUBTRACT, B),
};

static void run(const __code uint8_t *program, uint8_t steps)
{
    p.program = program;
    p.left = steps;
}
#define RUN(program) run(program, sizeof program / 2)

static const __xdata uint8_t *operand(uint8_t i) { return i < OX ? p.reg[i] : p.other + ((i - OX) << 5); }

static void calculate(void)
{
    uint8_t what = *p.program++, with = *p.program++;
    p.left--;
    field_a(operand(with >> 4));
    field_b(operand(with & 15));
    if (what & ADD) field_add();
    else if (what & SUBTRACT) field_subtract();
    else field_multiply();
    field_out(p.reg[what & 15]);
    time_poll();
}

// --- a point times a number ---

enum { TABLE, DIGITS, INVERSE, LEAVING, DONE };

bool p256_start(const __xdata uint8_t *number, const __xdata uint8_t *point)
{
    memcpy(p.number, number, 32);
    if (point) {
        turn_round(p.reg[X], point);
        turn_round(p.reg[Y], point + 32);
    } else {
        turn_round(p.reg[X], generator);
        turn_round(p.reg[Y], generator + 32);
    }
    if (subtract(p.reg[X], prime) || subtract(p.reg[Y], prime)) return false;
    memcpy(p.reg[Z], one, 32);
    memcpy(p.reg[C], curve_b, 32);
    memcpy(p.reg[D], prime_form, 32);
    RUN(entering);
    while (p.left) calculate();
    reduce(p.reg[A], prime);
    if (!zero(p.reg[A])) return false;
    p.phase = TABLE;
    p.turn = 0;
    return true;
}

// 1, 2, 3 .. 15 times the point
static void next_of_table(void)
{
    memcpy(p.table[++p.turn], p.reg[X], 96);
    if (p.turn == 15) {
        p.phase = DIGITS;
        p.turn = 64;
        p.pause = 0;
        p.nothing = true;
    } else if (p.turn & 1) {
        memcpy(p.reg[X], p.table[(p.turn + 1) >> 1], 96);
        RUN(doubling);
    } else {
        p.other = p.table[1];
        RUN(adding);
    }
}

// The number four bits at a time from the top: 16 times what there is, plus the table's entry for these
static void next_digit(void)
{
    uint8_t digit;
    if (p.pause) {
        p.pause--;
        if (!p.nothing) RUN(doubling);
        return;
    }
    if (!p.turn) {
        p.phase = INVERSE;
        p.turn = 255;
        memcpy(p.reg[A], p.reg[Z], 32);
        return;
    }
    p.turn--;
    digit = p.number[p.turn >> 1];
    digit = p.turn & 1 ? digit >> 4 : digit & 15;
    if (digit) {
        if (p.nothing) memcpy(p.reg[X], p.table[digit], 96);
        else {
            p.other = p.table[digit];
            RUN(adding);
        }
        p.nothing = false;
    }
    if (p.turn) p.pause = 4;
}

// Is bit `i` set in modulus - 2? Both end in a byte from which 2 can be taken.
static bool in_power(const __code uint8_t *modulus, uint8_t i)
{
    uint8_t v = modulus[i >> 3];
    if (i < 8) v -= 2;
    return v >> (i & 7) & 1;
}

bool p256_step(void)
{
    if (p.left) calculate();
    else if (p.phase == TABLE) next_of_table();
    else if (p.phase == DIGITS) next_digit();
    else if (p.phase == INVERSE) {
        if (p.turn) run(power, in_power(prime, --p.turn) ? 2 : 1);
        else {
            memset(p.reg[D], 0, 32);
            p.reg[D][0] = 1;
            p.phase = LEAVING;
            RUN(leaving);
        }
    } else if (p.phase == LEAVING) {
        reduce(p.reg[X], prime);
        reduce(p.reg[Y], prime);
        turn_round(p.point, p.reg[X]);
        turn_round(p.point + 32, p.reg[Y]);
        p.phase = DONE;
    }
    return p.phase == DONE;
}

// --- modulo n, the number of points ---

bool p256_number_ok(const __xdata uint8_t *number) { return !subtract(number, order) && !zero(number); }

// a * b / 2^256. One of them has to be below n.
static void number_multiply(__xdata uint8_t *to, const __xdata uint8_t *a, const __xdata uint8_t *b)
{
    uint8_t i, k, x;
    uint16_t v, top;
    __xdata uint8_t *w = p.wide;
    memset(w, 0, 33);
    for (i = 0; i < 32; i++) {
        x = a[i];
        v = 0;
        for (k = 0; k < 32; k++) {
            v = (v >> 8) + w[k];
            v += (uint16_t)x * b[k];
            w[k] = v;
        }
        top = (v >> 8) + w[32];
        x = w[0] * ORDER_INVERSE;
        v = 0;
        for (k = 0; k < 32; k++) {
            v = (v >> 8) + w[k];
            v += (uint16_t)x * order[k];
            if (k) w[k - 1] = v;
        }
        top += v >> 8;
        w[31] = top;
        w[32] = top >> 8;
        time_poll();
    }
    if (subtract(w, order) || w[32]) memcpy(to, rest, 32);
    else memcpy(to, w, 32);
}

void number_invert_start(const __xdata uint8_t *number)
{
    memcpy(p.reg[B], order_form, 32);
    number_multiply(p.reg[B], number, p.reg[B]);
    memcpy(p.reg[A], p.reg[B], 32);
    p.turn = 255;
}

bool number_invert_step(__xdata uint8_t *inverse)
{
    number_multiply(p.reg[A], p.reg[A], p.reg[A]);
    if (in_power(order, --p.turn)) number_multiply(p.reg[A], p.reg[A], p.reg[B]);
    if (p.turn) return false;
    memcpy(inverse, p.reg[A], 32);
    return true;
}

void number_from_point(__xdata uint8_t *r, const __xdata uint8_t *point)
{
    turn_round(r, point);
    reduce(r, order);
}

// (hash + r * key) / k
void number_sign(__xdata uint8_t *s, const __xdata uint8_t *hash, const __xdata uint8_t *key, const __xdata uint8_t *r, const __xdata uint8_t *inverse)
{
    uint8_t i;
    uint16_t v = 0;
    memcpy(p.reg[C], order_form, 32);
    number_multiply(p.reg[C], r, p.reg[C]);
    number_multiply(s, key, p.reg[C]);
    turn_round(p.reg[C], hash);
    reduce(p.reg[C], order);
    for (i = 0; i < 32; i++) {
        v = (v >> 8) + p.reg[C][i] + s[i];
        p.reg[C][i] = v;
    }
    if (v >> 8) {                       // 2^256 is lost, and is made up for by leaving out the borrow
        subtract(p.reg[C], order);
        memcpy(p.reg[C], rest, 32);
    }
    number_multiply(s, p.reg[C], inverse);
}
