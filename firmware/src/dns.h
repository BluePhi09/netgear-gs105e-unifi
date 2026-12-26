// Asks the DNS server for "unifi", the name under which UniFi devices look for their controller.
#ifndef DNS_H
#define DNS_H

#include <stdint.h>

extern __xdata uint8_t dns_controller[4];      // its answer, or zeros
void dns_start(const __xdata uint8_t *server);
void dns_arp(const __xdata uint8_t *mac, const __xdata uint8_t *ip);
void dns_in(uint16_t len);
void dns_poll(void);

#endif
