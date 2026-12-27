#include <string.h>
#include "gcm.h"
#include "hw.h"
#include "inform.h"
#include "lent.h"
#include "net.h"
#include "random.h"
#include "settings.h"

#define t lent.tls
#define text ((__xdata uint8_t *)lent.p256.table)        // not needed any more when there is some

__xdata bool tls_ready, tls_busy;
static __xdata bool started, used;      // `lent` is ours; what was made for one connection is used up

#define HELLO_TIME 10                   // seconds
#define TIME 90
#define STEPS 6                         // of calculating between two looks at the network: about 12 ms

enum { CHANGE_CIPHER = 20, ALERT, HANDSHAKE, APPLICATION };          // records
enum { CLIENT_HELLO = 1, SERVER_HELLO, CERTIFICATE = 11, SERVER_KEY = 12, SERVER_DONE = 14, CLIENT_KEY = 16, FINISHED = 20 };
enum { UNEXPECTED = 10, BAD_RECORD = 20, OVERFLOW = 22, NO_COMMON = 40, ILLEGAL = 47, DECODE = 50, DECRYPT = 51, NO_VERSION = 70 };
#define SUITE 0xC02B
#define SUITE_RENEGOTIATION 0x00FF      // says the same as the extension
#define CURVE 23
#define SIGNATURE 0x0403                // ECDSA with P-256 and SHA-256
enum { EXT_CURVES = 10, EXT_SIGNATURES = 13, EXT_EXTENDED = 23, EXT_VERSIONS = 43, EXT_RENEGOTIATION = 0xFF01 };

// --- writing ---

static __xdata uint8_t *__xdata at;

static void byte(uint8_t v) { *at++ = v; }

static void bytes(const uint8_t *from, uint8_t n)
{
    while (n--) byte(*from++);
}

static void two(uint16_t v)
{
    byte(v >> 8);
    byte(v);
}

// Goes back to where a length was left open.
static void put_length(__xdata uint8_t *where, uint16_t len)
{
    where[0] = len >> 8;
    where[1] = len;
}

static __xdata uint8_t *skip_length(void)
{
    at += 2;
    return at - 2;
}

static void integer(const __xdata uint8_t *number)       // DER; the number has its lowest byte first
{
    uint8_t n = 32;
    while (n > 1 && !number[n - 1]) n--;
    byte(2);
    byte(number[n - 1] & 0x80 ? n + 1 : n);
    if (number[n - 1] & 0x80) byte(0);
    while (n--) byte(number[n]);
}

// Signs t.hash with the certificate's key and the numbers made for it. They must never sign anything else.
static void signature(void)
{
    __xdata uint8_t *start = at;
    number_sign(t.s, t.hash, t.key, t.nonce_r, t.nonce_inverse);
    memset(t.nonce_inverse, 0, 32);
    two(0x3000);
    integer(t.nonce_r);
    integer(t.s);
    start[1] = at - start - 2;
}

// --- the certificate ---

// The controller wants a name in it that is "ui.com", and does not look at who has signed it. So this one is made by the
// switch itself, with a key that it has made up.
#define ECDSA_SHA256 0x30, 10, 6, 8, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 4, 3, 2
#define NAME_UI 0x30, 17, 0x31, 15, 0x30, 13, 6, 3, 0x55, 4, 3, 0x0C, 6, 'u', 'i', '.', 'c', 'o', 'm'
#define SIGNED (3 + 176)
static const __code uint8_t certificate_start[] = {
    0x30, 0x82, 0, 0,
    0x30, 0x81, 176, 2, 1, 1, ECDSA_SHA256, NAME_UI,
    0x30, 30, 0x17, 13, '2', '0', '0', '1', '0', '1', '0', '0', '0', '0', '0', '0', 'Z',
    0x17, 13, '4', '9', '1', '2', '3', '1', '2', '3', '5', '9', '5', '9', 'Z', NAME_UI,
    0x30, 89, 0x30, 19, 6, 7, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 2, 1, 6, 8, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 3, 1, 7, 3, 66, 0, 4
};
static const __code uint8_t certificate_middle[] = {ECDSA_SHA256, 3, 0, 0};
_Static_assert(sizeof certificate_start + 64 == 4 + SIGNED, "a length in the certificate is wrong");

static void make_certificate(void)
{
    __xdata uint8_t *length;
    at = t.certificate + 4 + SIGNED;
    sha_start();
    sha_add(t.certificate + 4, SIGNED);
    sha_end(t.hash);
    bytes(certificate_middle, sizeof certificate_middle);
    length = at - 2;
    signature();
    length[0] = at - length - 1;
    t.certificate_len = at - t.certificate;
    put_length(t.certificate + 2, t.certificate_len - 4);
}

// --- what is made beforehand ---

enum { NOTHING, OWN_KEY, FIRST_NONCE, FIRST_INVERSE, NONCE, INVERSE, SHARE, ALL };

static void random_number(__xdata uint8_t *to)
{
    do random_bytes(to);
    while (!p256_number_ok(to));
}

static void start_nonce(void)
{
    random_number(t.s);
    p256_start(t.s, 0);
}

static void next_made(void)
{
    switch (t.making) {
    case NOTHING:
        random_number(t.key);
        p256_start(t.key, 0);
        break;
    case OWN_KEY:
        at = t.certificate;
        bytes(certificate_start, sizeof certificate_start);
        bytes(lent.p256.point, 64);
        start_nonce();
        break;
    case FIRST_INVERSE:
        make_certificate();
        start_nonce();
        break;
    case FIRST_NONCE:
    case NONCE:
        number_from_point(t.nonce_r, lent.p256.point);
        number_invert_start(t.s);
        memset(t.s, 0, 32);
        break;
    case INVERSE:
        random_number(t.secret);
        p256_start(t.secret, 0);
        break;
    case SHARE:
        memcpy(t.share, lent.p256.point, 64);
        put_text("tls: ready\n");
    }
    t.making++;
}

static bool calculate(void)
{
    uint8_t n;
    for (n = 0; n < STEPS; n++)
        if (p256_step()) return true;
    return false;
}

static void make(void)
{
    if (t.making == FIRST_INVERSE || t.making == INVERSE) {
        if (!number_invert_step(t.nonce_inverse)) return;
    } else if (t.making != NOTHING && !calculate()) return;
    next_made();
}

// --- the connection ---

enum { CLOSED, WAIT_HELLO, WAIT_KEY, AGREE, WAIT_CHANGE, WAIT_FINISHED, WAIT_TEXT, OVER };

void tls_open(void) __banked
{
    t.in_len = 0;
    t.failed = tls_busy = false;
    t.state = WAIT_HELLO;
    t.deadline = uptime + HELLO_TIME;
}

void tls_data(const __xdata uint8_t *data, uint16_t len) __banked
{
    if (!started) return;
    if (len > TLS_IN - t.in_len) {
        t.failed = true;
        return;
    }
    memcpy(t.in + t.in_len, data, len);
    t.in_len += len;
}

// Records of ours: header, and behind it what is there already. `at` is the end.
static void record(__xdata uint8_t *start, uint8_t type)
{
    start[0] = type;
    start[1] = start[2] = 3;
    put_length(start + 3, at - start - 5);
}

static void seal_header(const __xdata uint8_t *salt, uint8_t count, uint8_t type, uint16_t len)
{
    memcpy(t.nonce, salt, 4);
    memset(t.header, 0, 7);
    t.header[7] = count;
    t.header[8] = type;
    t.header[9] = t.header[10] = 3;
    put_length(t.header + 11, len);
}

// Encrypts the `len` bytes behind a header and 8 bytes at `start`.
static void sealed_record(__xdata uint8_t *start, uint8_t type, uint8_t len)
{
    seal_header(t.keys + 36, t.write_count, type, len);
    memset(t.nonce + 4, 0, 7);
    t.nonce[11] = t.write_count++;
    memcpy(start + 5, t.nonce + 4, 8);
    gcm_start(t.keys + 16, t.nonce, 12, t.header, 13);
    gcm_seal(start + 13, len);
    at = start + 13 + len + GCM_TAG;
    record(start, type);
}

static void fail(uint8_t alert)
{
    put_text("tls: alert ");
    put_hex(alert);
    put_char('\n');
    at = t.out + (t.state == WAIT_TEXT ? 13 : 5);
    byte(2);
    byte(alert);
    if (t.state == WAIT_TEXT) sealed_record(t.out, ALERT, 2);
    else record(t.out, ALERT);
    tls_say(t.out, at - t.out, true);
    t.state = OVER;
}

static void transcript_add(const __xdata uint8_t *data, uint16_t len)
{
    memcpy(&lent.sha, &t.transcript, sizeof t.transcript);
    sha_add(data, len);
    memcpy(&t.transcript, &lent.sha, sizeof t.transcript);
}

static void transcript_hash(void)
{
    memcpy(&lent.sha, &t.transcript, sizeof t.transcript);
    sha_end(t.hash);
}

// TLS's pseudorandom function. What it is given stands in t.work from byte 32 on, up to `at`.
static void expand(const __xdata uint8_t *secret, uint8_t secret_len, __xdata uint8_t *to, uint8_t len)
{
    uint8_t seed = at - t.work - 32, n;
    hmac(secret, secret_len, t.work + 32, seed, t.work);
    for (;;) {
        hmac(secret, secret_len, t.work, 32 + seed, t.hmac);
        n = len < 32 ? len : 32;
        memcpy(to, t.hmac, n);
        len -= n;
        if (!len) return;
        to += n;
        hmac(secret, secret_len, t.work, 32, t.work);
    }
}

static void label(const __code char *name)
{
    at = t.work + 32;
    while (*name) byte(*name++);
}

// --- ClientHello ---

static const __xdata uint8_t *__xdata from, *__xdata part;
static __xdata uint16_t from_len, part_len;

static uint16_t get_two(const __xdata uint8_t *p) { return (uint16_t)p[0] << 8 | p[1]; }

static bool skip(uint16_t n)
{
    if (n > from_len) return false;
    from += n;
    from_len -= n;
    return true;
}

// A length of one or two bytes and what it is the length of, into `part`
static bool take(uint8_t length_bytes)
{
    const __xdata uint8_t *length = from;
    if (!skip(length_bytes)) return false;
    part_len = length_bytes == 1 ? *length : get_two(length);
    part = from;
    return skip(part_len);
}

static bool in_list(const __xdata uint8_t *list, uint16_t len, uint16_t wanted)
{
    for (; len > 1; list += 2, len -= 2)
        if (get_two(list) == wanted) return true;
    return false;
}

static __xdata bool renegotiation;

// 0, or the alert it deserves
static uint8_t read_extensions(void)
{
    __xdata uint16_t type;
    while (from_len) {
        type = get_two(from);
        if (!skip(2) || !take(2)) return DECODE;
        if (type == EXT_EXTENDED) t.extended = true;
        else if (type == EXT_RENEGOTIATION) {
            if (part_len != 1 || part[0]) return NO_COMMON;
            renegotiation = true;
        } else if (type == EXT_CURVES || type == EXT_SIGNATURES) {
            if (part_len < 2 || get_two(part) != part_len - 2) return DECODE;
            if (!in_list(part + 2, part_len - 2, type == EXT_CURVES ? CURVE : SIGNATURE)) return NO_COMMON;
        } else if (type == EXT_VERSIONS) {
            if (!part_len || part[0] != part_len - 1) return DECODE;
            if (!in_list(part + 1, part_len - 1, 0x0303)) return NO_VERSION;
        }
    }
    return 0;
}

static uint8_t read_hello(const __xdata uint8_t *hello, uint16_t len)
{
    from = hello;
    from_len = len;
    t.extended = renegotiation = false;
    if (!skip(34)) return DECODE;
    if (hello[0] != 3 || hello[1] < 3) return NO_VERSION;
    memcpy(t.client_random, hello + 2, 32);
    if (!take(1) || part_len > 32) return DECODE;                    // a session to go on with: there is none
    if (!take(2)) return DECODE;
    if (!in_list(part, part_len, SUITE)) return NO_COMMON;
    if (in_list(part, part_len, SUITE_RENEGOTIATION)) renegotiation = true;
    if (!take(1)) return DECODE;
    if (!part_len || part[part_len - 1]) return ILLEGAL;             // "no compression" is the only one there is
    if (!from_len) return 0;
    if (!take(2) || from_len) return DECODE;
    from = part;
    from_len = part_len;
    return read_extensions();
}

// ServerHello, Certificate, ServerKeyExchange and ServerHelloDone, in one record
static void answer_hello(void)
{
    __xdata uint8_t *start, *length, *signature_length;
    random_bytes(t.server_random);

    at = t.out + 5;
    byte(SERVER_HELLO);
    byte(0);
    two(2 + 32 + 1 + 2 + 1 + 2 + (t.extended ? 4 : 0) + (renegotiation ? 5 : 0));
    two(0x0303);
    bytes(t.server_random, 32);
    byte(0);
    two(SUITE);
    byte(0);
    two((t.extended ? 4 : 0) + (renegotiation ? 5 : 0));
    if (t.extended) {
        two(EXT_EXTENDED);
        two(0);
    }
    if (renegotiation) {
        two(EXT_RENEGOTIATION);
        two(1);
        byte(0);
    }

    byte(CERTIFICATE);
    byte(0);
    two(t.certificate_len + 6);
    byte(0);
    two(t.certificate_len + 3);
    byte(0);
    two(t.certificate_len);
    memcpy(at, t.certificate, t.certificate_len);
    at += t.certificate_len;

    byte(SERVER_KEY);
    byte(0);
    length = skip_length();
    start = at;
    byte(3);                             // a curve by its name
    two(CURVE);
    byte(65);
    byte(4);
    bytes(t.share, 64);
    sha_start();
    sha_add(t.client_random, 32);
    sha_add(t.server_random, 32);
    sha_add(start, at - start);
    sha_end(t.hash);
    two(SIGNATURE);
    signature_length = skip_length();
    signature();
    put_length(signature_length, at - signature_length - 2);
    put_length(length, at - length - 2);

    byte(SERVER_DONE);
    byte(0);
    two(0);
    record(t.out, HANDSHAKE);
    transcript_add(t.out + 5, at - t.out - 5);
    tls_say(t.out, at - t.out, false);
}

// --- the rest of the handshake ---

static void make_keys(void)
{
    // lent.p256.point begins with the shared secret
    if (t.extended) {
        label("extended master secret");
        transcript_hash();
        bytes(t.hash, 32);
    } else {
        label("master secret");
        bytes(t.client_random, 32);
        bytes(t.server_random, 32);
    }
    expand(lent.p256.point, 32, t.master, 48);
    label("key expansion");
    bytes(t.server_random, 32);
    bytes(t.client_random, 32);
    expand(t.master, 48, t.keys, 40);    // theirs and ours, then 4 bytes for the nonces of each
    memset(t.secret, 0, 32);
    memset(lent.p256.point, 0, 64);
    memset(lent.p256.number, 0, 32);
    t.read_count = t.write_count = 0;
}

static void finished(const __code char *name, __xdata uint8_t *to)
{
    transcript_hash();
    label(name);
    bytes(t.hash, 32);
    to[0] = FINISHED;
    to[1] = to[2] = 0;
    to[3] = 12;
    expand(t.master, 48, to + 4, 12);
}

static bool same(const __xdata uint8_t *a, const __xdata uint8_t *b, uint8_t n)
{
    uint8_t wrong = 0;
    while (n--) wrong |= *a++ ^ *b++;
    return !wrong;
}

static void answer_finished(void)
{
    t.out[0] = CHANGE_CIPHER;
    t.out[1] = t.out[2] = 3;
    t.out[3] = 0;
    t.out[4] = t.out[5] = 1;
    finished("server finished", t.out + 6 + 13);
    sealed_record(t.out + 6, HANDSHAKE, 16);
    tls_say(t.out, at - t.out, false);
}

// --- records that came ---

static void heard_hello(const __xdata uint8_t *data, uint16_t len)
{
    uint8_t alert;
    if (len < 4 || data[0] != CLIENT_HELLO) {
        fail(UNEXPECTED);
        return;
    }
    if (data[1] || get_two(data + 2) != len - 4) {
        fail(DECODE);
        return;
    }
    tls_busy = true;
    t.deadline = uptime + TIME;
    alert = read_hello(data + 4, len - 4);
    if (alert) {
        fail(alert);
        return;
    }
    put_text("tls: a controller\n");
    sha_start();
    memcpy(&t.transcript, &lent.sha, sizeof t.transcript);
    transcript_add(data, len);
    used = true;
    tls_ready = false;
    answer_hello();
    t.state = WAIT_KEY;
}

static void heard_key(const __xdata uint8_t *data, uint16_t len)
{
    if (len != 4 + 66 || data[0] != CLIENT_KEY || data[1] || data[2] || data[3] != 66 || data[4] != 65 || data[5] != 4) {
        fail(DECODE);
        return;
    }
    transcript_add(data, len);
    if (!p256_start(t.secret, data + 6)) {
        fail(ILLEGAL);
        return;
    }
    t.state = AGREE;
}

static void heard_finished(const __xdata uint8_t *data, uint16_t len)
{
    __xdata uint8_t *right = t.work + 32 + 64;
    if (len != 16) {
        fail(DECODE);
        return;
    }
    finished("client finished", right);
    if (!same(data, right, 16)) {
        fail(DECRYPT);
        return;
    }
    transcript_add(data, len);
    answer_finished();
    t.state = WAIT_TEXT;
}

// Adopted: the memory goes back to inform.c.
static void leave(void)
{
    started = tls_ready = tls_busy = false;
    memset(&lent, 0, sizeof lent);
}

// Is the object at an end that `text` begins with?
static bool whole(void)
{
    const __xdata uint8_t *p;
    uint8_t depth = 0;
    bool quoted = false;
    for (p = text; *p; p++) {
        if (*p == '"') quoted = !quoted;
        else if (quoted) {
            if (*p == '\\' && p[1]) p++;
        } else if (*p == '{') depth++;
        else if (*p == '}' && !--depth) return true;
    }
    return false;
}

static void heard_text(const __xdata uint8_t *data, uint16_t len)
{
    if (len >= TLS_TEXT - t.text_len) {
        fail(OVERFLOW);
        return;
    }
    memcpy(text + t.text_len, data, len);
    t.text_len += len;
    text[t.text_len] = 0;
    if (!whole()) return;
    tls_peer(t.hash);
    if (!inform_adopt(text, t.hash)) {
        fail(ILLEGAL);
        return;
    }
    tls_say(0, 0, true);
    leave();
}

// Takes the encryption off in place: what is left begins 8 bytes later.
static bool open_record(__xdata uint8_t *data, uint16_t len, uint8_t type)
{
    if (len < 8 + GCM_TAG || t.read_count == 255) return false;
    len -= 8 + GCM_TAG;
    seal_header(t.keys + 32, t.read_count++, type, len);
    memcpy(t.nonce + 4, data, 8);
    gcm_start(t.keys, t.nonce, 12, t.header, 13);
    return gcm_open(data + 8, len);
}

static void heard(uint8_t type, __xdata uint8_t *data, uint16_t len)
{
    if (t.state >= WAIT_FINISHED) {
        if (!open_record(data, len, type)) {
            fail(BAD_RECORD);
            return;
        }
        data += 8;
        len -= 8 + GCM_TAG;
    }
    if (type == ALERT) {
        put_text("tls: they say ");
        put_hex(len == 2 ? data[1] : 255);
        put_char('\n');
        tls_say(0, 0, true);
        t.state = OVER;
    } else if (t.state == WAIT_HELLO && type == HANDSHAKE) heard_hello(data, len);
    else if (t.state == WAIT_KEY && type == HANDSHAKE) heard_key(data, len);
    else if (t.state == WAIT_CHANGE && type == CHANGE_CIPHER && len == 1 && data[0] == 1) t.state = WAIT_FINISHED;
    else if (t.state == WAIT_FINISHED && type == HANDSHAKE) heard_finished(data, len);
    else if (t.state == WAIT_TEXT && type == APPLICATION) heard_text(data, len);
    else fail(UNEXPECTED);
}

// False: there is no whole one.
static bool next_record(void)
{
    uint16_t len;
    if (t.failed) {
        fail(OVERFLOW);
        return true;
    }
    if (t.in_len < 5) return false;
    len = get_two(t.in + 3);
    if (t.in[0] < CHANGE_CIPHER || t.in[0] > APPLICATION || t.in[1] != 3) fail(UNEXPECTED);
    else if (len > TLS_IN - 5) fail(OVERFLOW);
    else {
        len += 5;
        if (t.in_len < len) return false;
        heard(t.in[0], t.in + 5, len - 5);
        if (!started) return true;       // adopted: nothing of `t` is ours any more
        t.in_len -= len;
        memmove(t.in, t.in + len, t.in_len);
    }
    return true;
}

void tls_poll(void) __banked
{
    if (settings.adopted) {
        if (!started) return;
        leave();                         // by an answer to an inform, while this was going on
        tls_drop();
        return;
    }
    if (!started) {
        started = true;                  // with whatever the memory holds: random.c does not mind
        used = false;
        t.making = NOTHING;
        t.state = CLOSED;
    }
    tls_ready = t.making == ALL && !used;
    if (t.state == CLOSED) {
        if (t.making != ALL) make();
        return;
    }

    // First what they said, then whether they are still there: the controller says its word and hangs up
    if (t.state != AGREE && t.state != OVER && next_record()) return;
    if (!tls_connected()) {
        t.state = CLOSED;
        tls_busy = false;
        if (used) {
            used = false;
            start_nonce();
            t.making = NONCE;
        }
    } else if (uptime >= t.deadline) tls_drop();
    else if (t.state == AGREE && calculate()) {
        make_keys();
        t.text_len = 0;
        t.state = WAIT_CHANGE;
    }
}
