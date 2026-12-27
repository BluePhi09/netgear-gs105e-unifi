// Gives the switch back to Netgear's bootloader when this firmware keeps failing. Every start burns one byte of a flash
// sector; a start that went well marks its byte. After FAILED_STARTS unmarked ones in a row the next start goes to the
// bootloader, which offers an upload page.
// A start went well when it ran for HEALTHY_AFTER seconds and this very build has ever had a TCP connection. So with a build
// that runs, but has no network on the real switch, switching it off and on five times is the way back.
#ifndef GUARD_H
#define GUARD_H

#include <stdint.h>

#define FAILED_STARTS 5
#define HEALTHY_AFTER 20      // seconds

extern __xdata uint8_t start_number[4];   // no other start has had this one
void guard_start(void);
void guard_connected(void);   // somebody was reached, or reached us
void guard_poll(void);

#endif
