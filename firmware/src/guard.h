// Gives the switch back to Netgear's bootloader when this firmware keeps failing. Every start burns one byte of a flash
// sector; a start that went well marks its byte. After FAILED_STARTS unmarked ones in a row the next start goes to the
// bootloader, which offers an upload page.
#ifndef GUARD_H
#define GUARD_H

#define FAILED_STARTS 5
#define HEALTHY_AFTER 20      // seconds

void guard_start(void);
void guard_poll(void);

#endif
