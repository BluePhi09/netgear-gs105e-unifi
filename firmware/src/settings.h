// What outlives a restart. Two flash sectors take turns, so losing power while writing leaves the older copy.
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdbool.h>
#include <stdint.h>
#include "network.h"

#define PASSWORD 33

typedef struct {
    uint8_t magic[4];
    uint32_t number;               // the higher one of the two copies counts
    uint8_t controller[4];         // the one that adopted the switch, or zeros: see inform_controller()
    bool adopted;
    uint8_t key[16];
    uint8_t cfgversion[17];        // text
    uint8_t server_time[16];       // text: the controller's clock in the last message that was obeyed
    network_t network;
    bool dark;                     // lights off
    uint8_t password[PASSWORD];    // text, for the web page; empty: the one on the label, see http.c
    uint8_t sum;                   // last: makes all bytes add up to 0x5A
} settings_t;

extern __xdata settings_t settings;
void settings_load(void);
bool settings_save(void);
// True while `settings` holds something that must not outlive a restart, a network config on trial: nothing is saved.
extern __xdata bool settings_frozen;
void settings_forget_adoption(void);
void settings_defaults(void);       // the password too
extern __xdata bool button_long;   // held for 5 seconds by now
void button_poll(void);            // held for 5 to 15 seconds: defaults, and a restart; longer: to the bootloader, and nothing is lost

#endif
