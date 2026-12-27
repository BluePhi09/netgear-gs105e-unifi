#include <string.h>
#include "sfr.h"      // before net.h
#include "dns.h"
#include "hw.h"
#include "net.h"
#include "switch.h"

#define PORT 53124
#define TRIES 4
#define AGAIN 300             // seconds until it is asked anew

__xdata uint8_t dns_controller[4];
static __xdata uint8_t server[4], hop[4], tries;
static __xdata uint32_t next;
static __xdata uint16_t id;

static const __code uint8_t question[] = {5, 'u', 'n', 'i', 'f', 'i', 0, 0, 1, 0, 1};      // type A, class IN

void dns_start(const __xdata uint8_t *s)
{
    if (!memcmp(server, s, 4)) return;       // a lease that was renewed: what is known stays, and is asked again in time
    memcpy(server, s, 4);
    memset(dns_controller, 0, 4);
    net_hop(server, hop);
    tries = 0;
    next = uptime + 1;
}

void dns_poll(void)
{
    if (uptime < next || !get32(server) || !get32(hop) || !get32(my_ip)) return;
    if (++tries > TRIES) {
        tries = 0;
        next = uptime + AGAIN;
        return;
    }
    next = uptime + 2;
    arp_send(1, everyone, hop);              // the question follows when this is answered
    id = get16(entropy + 2);
}

void dns_arp(const __xdata uint8_t *mac, const __xdata uint8_t *ip)
{
    __xdata uint8_t *u = tx_frame + L4;
    if (!tries || memcmp(ip, hop, 4)) return;
    memset(u, 0, 8 + 12);
    put16(u, PORT);
    put16(u + 2, 53);
    put16(u + 4, 8 + 12 + sizeof question);
    put16(u + 8, id);
    u[10] = 1;                               // please find out
    u[13] = 1;                               // one question
    memcpy(u + 20, question, sizeof question);
    send_ip(mac, server, 17, 8 + 12 + sizeof question);
}

void dns_in(uint16_t len)
{
    __xdata uint8_t *d = rx_frame + L4 + 8, *end = rx_frame + L4 + len, *p;
    uint8_t answers;
    if (!tries || len < 8 + 12 + sizeof question || get16(rx_frame + L4 + 2) != PORT || memcmp(rx_frame + IP_SRC, server, 4) ||
        get16(d) != id || !(d[2] & 0x80))
        return;
    tries = 0;
    next = uptime + AGAIN;
    memset(dns_controller, 0, 4);
    if (d[3] & 15 || get16(d + 4) != 1) return;
    answers = d[7];
    p = d + 12 + sizeof question;
    while (answers--) {
        uint16_t size;
        while (p < end && *p && *p < 0xC0) p += *p + 1;
        if (p >= end) return;
        p += *p ? 2 : 1;
        if (p + 10 > end) return;
        size = get16(p + 8);
        if (size > (uint16_t)(end - p) - 10) return;
        if (get16(p) == 1 && size == 4) {
            p += 10;
            // Some providers answer every unknown name with a server of theirs; a controller is in a private network
            if (*p == 10 || (*p == 192 && p[1] == 168) || (*p == 172 && (p[1] & 0xF0) == 16)) memcpy(dns_controller, p, 4);
            return;
        }
        p += size + 10;
    }
}
