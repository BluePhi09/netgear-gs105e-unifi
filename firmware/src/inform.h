// The UniFi side: tells the controller about the switch every half minute and does what the answers say.
#ifndef INFORM_H
#define INFORM_H

#include <stdint.h>

enum { INFORM_NOTHING, INFORM_FAILED, INFORM_PENDING, INFORM_CONNECTED, INFORM_REFUSED };
extern __xdata uint8_t inform_result;
void inform_poll(void);
void lights_poll(void);
void inform_controller(__xdata uint8_t *ip);     // the address in use
void inform_soon(void);

#endif
