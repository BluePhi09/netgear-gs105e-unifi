// Who is out there: the addresses the chip has learned at each port, and what LLDP says is plugged in.
#ifndef NEIGHBORS_H
#define NEIGHBORS_H

#include <stdint.h>

void hosts_scan(uint8_t uplink);       // reads the chip's address table
void hosts_out(uint8_t port);          // writes a port's addresses as JSON objects

void lldp_in(uint16_t len);
void lldp_poll(void);
void lldp_out(void);                   // writes the neighbours as JSON objects

#endif
