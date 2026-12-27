// Finds a controller in the same network, the way UniFi devices are found: UDP port 10001.
#ifndef DISCOVER_H
#define DISCOVER_H

#include <stdint.h>

extern __xdata uint8_t found_controller[4];    // or zeros
void discover_in(uint16_t len);
void discover_poll(void);
void discover_failed(const __xdata uint8_t *ip);     // no controller there after all

#endif
