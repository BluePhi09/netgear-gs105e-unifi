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

#define PORT 10001
#define EVERY 10
#define SHUN 60

__xdata uint8_t found_controller[4];
static __xdata uint8_t wrong[4];
static __xdata uint32_t wrong_until, next;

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

void discover_poll(void)
{
    __xdata uint8_t *u = tx_frame + L4;
    static __xdata uint8_t all_hosts[4];
    if (uptime < next || settings.adopted || get32(settings.controller) || get32(found_controller) ||
        inform_result == INFORM_PENDING || !get32(my_ip))
        return;
    next = uptime + EVERY;
    memset(u, 0, 12);
    put16(u, PORT);
    put16(u + 2, PORT);
    put16(u + 4, 12);
    u[8] = 2;
    u[9] = 8;
    memset(all_hosts, 255, 4);
    send_ip(everyone, all_hosts, 17, 12);
}
