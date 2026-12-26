// VLANs and ports: read from the controller's system_cfg, and put into the chip.
#ifndef NETWORK_H
#define NETWORK_H

#include <stdbool.h>
#include <stdint.h>
#include "switch.h"

#define VLANS 32

typedef struct {
    uint16_t id;
    uint8_t members, untagged;     // a bit for each port, port 1 lowest
} vlan_t;

typedef struct {
    uint8_t count;                 // 0: no VLANs, every frame passes as it is, like in an unmanaged switch
    uint8_t off;                   // a bit for each port that is switched off
    uint16_t management;           // the VLAN this processor is in
    uint16_t native[PORTS];
    vlan_t vlan[VLANS];
} network_t;

void network_defaults(__xdata network_t *n);
bool network_parse(const __xdata uint8_t *config, __xdata network_t *n);   // false: not something this switch can do
void network_start(void);          // once, before the first network_apply()
void network_apply(const __xdata network_t *n);

#endif
