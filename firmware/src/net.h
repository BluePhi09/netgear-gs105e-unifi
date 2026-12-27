// A small IPv4 stack: ARP, ping, DHCP client, and TCP with one segment under way at a time. Its two servers have one connection each.
#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stdint.h>

extern __xdata uint8_t my_mac[6];
extern __xdata uint8_t my_ip[4];         // all zero while there is none
extern __xdata uint8_t my_netmask[4];
extern __xdata uint8_t my_gateway[4];
extern __xdata bool from_dhcp;            // false: one that was set, or the one on the label
extern __xdata uint8_t dhcp_controller[4];     // the UniFi controller the DHCP server names (option 43), or zeros
extern __xdata uint8_t entropy[8];             // stirred by when packets come and what is in them

void net_start(void);
void net_poll(void);
void net_address(const __xdata uint8_t *ip, const __xdata uint8_t *netmask, const __xdata uint8_t *gateway);    // zeros: DHCP
void net_moved(void);                     // we are in another network now: an address from a DHCP server is asked for anew
void net_hop(const __xdata uint8_t *ip, __xdata uint8_t *hop);     // whom to send to on the way there

// The server on port 80. It calls these:
void http_open(void);
void http_data(const __xdata uint8_t *data, uint16_t len);

// and is answered with this: sends `len` bytes, which must stay where they are until tcp_idle(), then closes
void tcp_answer(const __xdata uint8_t *data, uint16_t len);
bool tcp_idle(void);

// The one on port 22 is tls.c. It is answered with these:
void tls_say(const __xdata uint8_t *data, uint16_t len, bool close) __banked;     // `data` must stay until they answer
bool tls_connected(void) __banked;
void tls_drop(void) __banked;
void tls_peer(__xdata uint8_t *ip) __banked;

// For the other modules that speak on the network
#ifndef MSS
#define MSS 1460
#endif
#define IP 14
#define IP_SRC (IP + 12)
#define L4 (IP + 20)            // in a frame without IP options
#define FIN 1
#define SYN 2
#define RST 4
#define PSH 8
#define ACK 16
extern __xdata uint8_t everyone[6];
uint16_t get16(const __xdata uint8_t *p);
uint32_t get32(const __xdata uint8_t *p);
void put16(__xdata uint8_t *p, uint16_t v);
void put32(__xdata uint8_t *p, uint32_t v);
void send_ip(const __xdata uint8_t *mac, const __xdata uint8_t *ip, uint8_t proto, uint16_t len);
void arp_send(uint8_t op, const __xdata uint8_t *mac, const __xdata uint8_t *ip);
void tcp_refuse(uint16_t len);

#endif
