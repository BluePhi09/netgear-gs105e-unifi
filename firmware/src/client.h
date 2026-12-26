// One outgoing TCP connection: sends a request, collects the answer until the other side closes.
#ifndef CLIENT_H
#define CLIENT_H

#include <stdint.h>

enum { CLIENT_IDLE, CLIENT_ARP, CLIENT_SYN, CLIENT_SEND, CLIENT_RECEIVE, CLIENT_DONE, CLIENT_FAILED };
extern __xdata uint8_t client_state;
extern __xdata uint8_t client_port_in;        // the switch port the other side is behind
extern __xdata uint16_t client_got;           // length of the answer
extern __xdata uint16_t client_local;         // our TCP port

// `answer` may be the same memory as `data`: it is written only when all of `data` has arrived over there.
void client_start(const __xdata uint8_t *ip, uint16_t port, const __xdata uint8_t *data, uint16_t len, __xdata uint8_t *answer, uint16_t size);
void client_poll(void);
void client_arp(const __xdata uint8_t *mac, const __xdata uint8_t *ip);
void client_in(uint16_t len);

#endif
