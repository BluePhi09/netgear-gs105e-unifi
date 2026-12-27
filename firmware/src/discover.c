// A switch that has no controller announces itself every ten seconds, as UniFi's own do (02 06): every controller in the
// network shows it then, and connects to it to adopt it (tls.c). The other way round, the switch looks for a controller:
// UniFi OS asks everybody for devices every ten seconds (01 00 00 00): who asks is taken for a controller. The Network
// application on a UniFi console answers our question (02 08) with 02 09 if it is set to be discoverable; without UniFi OS
// it neither asks nor answers.
// Others ask as well, UniFi's phone app for one, so an address where no controller answers is left alone for a while.
#include <string.h>
#include "sfr.h"      // before net.h
#include "discover.h"
#include "hw.h"
#include "inform.h"
#include "net.h"
#include "settings.h"
#include "switch.h"
#include "text.h"
#include "tls.h"

#define PORT 10001
#define EVERY 10
#define SHUN 60

__xdata uint8_t found_controller[4];
static __xdata uint8_t wrong[4];
static __xdata uint32_t wrong_until, next, next_announcement, announcements;

void discover_in(uint16_t len)
{
    static __xdata uint8_t hop[4];
    const __xdata uint8_t *u = rx_frame + L4, *from = rx_frame + IP_SRC;
    if (settings.adopted || get32(found_controller) || len < 12 || get16(u + 2) != PORT || !get32(my_ip)) return;
    if (!(get32(u + 8) == 0x01000000UL || (get16(u + 8) == 0x0209 && get16(u) == PORT))) return;
    net_hop(from, hop);
    if (!get32(from) || memcmp(hop, from, 4) || !memcmp(from, my_ip, 4)) return;         // only from our own network
    if (uptime < wrong_until && !memcmp(from, wrong, 4)) return;
    memcpy(found_controller, from, 4);
    inform_soon();
}

void discover_failed(const __xdata uint8_t *ip)
{
    if (settings.adopted || memcmp(ip, found_controller, 4)) return;
    memcpy(wrong, ip, 4);
    wrong_until = uptime + SHUN;
    memset(found_controller, 0, 4);
}

static void to_everyone(uint16_t len)       // from byte 8 of the UDP packet on
{
    __xdata uint8_t *u = tx_frame + L4;
    static __xdata uint8_t all_hosts[4];
    put16(u, PORT);
    put16(u + 2, PORT);
    put16(u + 4, 8 + len);
    put16(u + 6, 0);
    memset(all_hosts, 255, 4);
    send_ip(everyone, all_hosts, 17, 8 + len);
}

static void item(uint8_t type, uint8_t len)
{
    out_char(type);
    out_char(0);
    out_char(len);
}

static void text_item(uint8_t type, const char *text)
{
    item(type, strlen(text));
    out_text(text);
}

static void byte_item(uint8_t type, uint8_t v)
{
    item(type, 1);
    out_char(v);
}

static void number_item(uint8_t type, uint32_t v)
{
    static __xdata uint8_t bytes[4];
    uint8_t i;
    put32(bytes, v);
    item(type, 4);
    for (i = 0; i < 4; i++) out_char(bytes[i]);
}

static void address_item(uint8_t type, bool with_ip)
{
    uint8_t i;
    item(type, with_ip ? 10 : 6);
    for (i = 0; i < 6; i++) out_char(my_mac[i]);
    if (with_ip)
        for (i = 0; i < 4; i++) out_char(my_ip[i]);
}

// What a USW Flex Mini says about itself, in its order
static void announce(void)
{
    __xdata uint8_t *start = tx_frame + L4 + 8;
    out_start(start + 4, 300);
    address_item(0x02, true);
    address_item(0x01, false);
    number_item(0x0A, uptime);
    text_item(0x0B, (const char *)settings.network.name);
    text_item(0x0C, MODEL);
    text_item(0x14, "USW-Flex-Mini");
    text_item(0x03, "US.m487.boot_2.1.6+762.250807.1735");
    text_item(0x16, MODEL_VERSION);
    text_item(0x15, MODEL);
    byte_item(0x17, 1);                      // has no controller
    byte_item(0x18, 0);                      // locating
    byte_item(0x2C, 3);
    byte_item(0x19, 1);                      // asks for its address by DHCP, and has one
    byte_item(0x1A, from_dhcp);
    address_item(0x13, false);
    number_item(0x12, ++announcements);
    text_item(0x1B, "1.7.3");
    put16(start, 0x0206);
    put16(start + 2, out - start - 4);
    to_everyone(out - start);
}

void discover_poll(void)
{
    // Only while a controller that connects can be answered: one that tries in vain gives up on the switch, and does not
    // take its informs any more either. So an adopted switch says nothing, unlike UniFi's own: when it is forgotten, the
    // controller would connect before the switch knows of it.
    if (tls_ready && uptime >= next_announcement && get32(my_ip)) {
        next_announcement = uptime + EVERY;
        announce();
    }
    if (uptime < next || settings.adopted || get32(settings.controller) || get32(found_controller) ||
        inform_result == INFORM_PENDING || !get32(my_ip))
        return;
    next = uptime + EVERY;
    put32(tx_frame + L4 + 8, 0x02080000UL);
    to_everyone(4);
}
