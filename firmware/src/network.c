#include <string.h>
#include "hw.h"
#include "network.h"

#define ALL_PORTS 0x1F
#define CPU 0x80

void network_defaults(__xdata network_t *n)
{
    memset(n, 0, sizeof *n);
    n->management = 1;
}

// --- reading ---

static const __xdata uint8_t *__xdata at;

static bool word(const __code char *w)
{
    const __xdata uint8_t *p = at;
    while (*w)
        if (*p++ != (uint8_t)*w++) return false;
    at = p;
    return true;
}

static uint16_t number(void)
{
    uint16_t v = 0;
    while (*at >= '0' && *at <= '9') {
        if (v > 6000) return 0xFFFF;
        v = v * 10 + (*at++ - '0');
    }
    return v;
}

static bool last(const __code char *w) { return word(w) && (!*at || *at == '\n'); }

bool network_parse(const __xdata uint8_t *config, __xdata network_t *n)
{
    static __xdata uint16_t id[VLANS];
    static __xdata uint8_t usual[VLANS], special[VLANS], tagged[VLANS], untagged[VLANS], off[VLANS];
    uint8_t v, p, bit;
    uint16_t i;
    memset(id, 0, sizeof id);
    memset(usual, 0, VLANS);           // 0 not in it, 1 tagged, 2 untagged
    memset(special, 0, VLANS);         // ports that differ
    memset(tagged, 0, VLANS);
    memset(untagged, 0, VLANS);
    memset(off, 0, VLANS);
    network_defaults(n);
    for (p = 0; p < PORTS; p++) n->native[p] = 1;

    at = config;
    while (*at) {
        if (word("switch.vlan.")) {
            i = number();
            if (!i || i > VLANS) {
                put_text("network: too many VLANs\n");
                return false;
            }
            v = i - 1;
            if (word(".id=")) id[v] = number();
            else if (last(".status=disabled")) off[v] = 1;
            else if (word(".mode=")) usual[v] = last("tagged") ? 1 : last("untagged") ? 2 : 0;
            else if (word(".port.")) {
                p = number() - 1;
                if (p < PORTS && word(".mode=")) {
                    bit = 1 << p;
                    special[v] |= bit;
                    if (last("tagged")) tagged[v] |= bit;
                    else if (last("untagged")) untagged[v] |= bit;
                }
            }
        } else if (word("switch.port.")) {
            p = number() - 1;
            if (p < PORTS) {
                if (word(".pvid=")) n->native[p] = number();
                else if (last(".status=disabled")) n->off |= 1 << p;
            }
        } else if (word("switch.managementvlan=")) n->management = number();
        while (*at && *at++ != '\n') {}
        time_poll();
    }

    for (v = 0; v < VLANS; v++) {
        __xdata vlan_t *e = &n->vlan[n->count];
        if (!id[v] || off[v]) continue;
        if (id[v] > 4094) return false;
        e->id = id[v];
        e->untagged = untagged[v] | (usual[v] == 2 ? ALL_PORTS & ~special[v] : 0);
        e->members = e->untagged | tagged[v] | (usual[v] == 1 ? ALL_PORTS & ~special[v] : 0);
        n->count++;
    }
    if (!n->count) return true;
    for (v = 0; v < n->count; v++)
        if (n->vlan[v].id == n->management) return true;
    put_text("network: the management VLAN is not there\n");
    return false;
}

// --- writing ---

static __xdata uint16_t used[VLANS];   // the VLANs that are in the chip now
static __xdata uint8_t ports_off;

static void entry(uint16_t id, uint8_t members, uint8_t untagged)
{
    uint8_t guard = 0;
    reg_write(0x0510, (uint16_t)untagged << 8 | members);
    reg_write(0x0511, members ? 0x4000 : 0);      // addresses are learned for each VLAN by itself
    reg_write(0x0512, 0);
    reg_write(0x0501, id);
    reg_write(0x0500, 0x000B);                    // write, VLAN table
    while (reg_read(0x0502) & 0x2000 && ++guard) {}
}

// Untagged frames that come in on `port` belong to VLAN `id`.
static void native(uint8_t port, uint8_t slot, uint16_t id)
{
    uint16_t reg = 0x0700 + (port >> 1), v;
    reg_write(0x0728 + (slot << 2), 0x00BF);
    reg_write(0x0729 + (slot << 2), 0);
    reg_write(0x072A + (slot << 2), 0);
    reg_write(0x072B + (slot << 2), id);
    v = reg_read(reg);
    reg_write(reg, port & 1 ? (v & 0x00FF) | (uint16_t)slot << 8 : (v & 0xFF00) | slot);
}

void network_start(void)
{
    uint16_t id;
    reg_clear(0x07A8, 1);
    for (id = 0; id < 4096; id++) {
        entry(id, 0, 0);
        time_poll();
    }
    memset(used, 0, sizeof used);
    ports_off = ALL_PORTS;             // switch_start() left them down
}

void network_apply(const __xdata network_t *n)
{
    uint8_t v, k, p;
    if (n->count) {
        for (v = 0; v < n->count; v++) {
            uint8_t cpu = n->vlan[v].id == n->management ? CPU : 0;
            entry(n->vlan[v].id, n->vlan[v].members | cpu, n->vlan[v].untagged | cpu);
        }
        for (p = 0; p < PORTS; p++) {
            native(p, p, n->native[p]);
            reg_clear(0x000E + ((uint16_t)p << 5), 0x0030);      // tags as the table says
        }
        native(CPU_PORT, PORTS, n->management);
        reg_clear(0x000E + (CPU_PORT << 5), 0x0030);
        reg_write(0x07AA, 0);
        reg_write(0x07A9, ALL_PORTS | CPU);       // a port may only send into VLANs it is in
        reg_set(0x07A8, 1);
    } else reg_clear(0x07A8, 1);
    for (v = 0; v < VLANS; v++) {
        for (k = 0; k < n->count; k++)
            if (n->vlan[k].id == used[v]) break;
        if (used[v] && k == n->count) entry(used[v], 0, 0);
    }
    for (v = 0; v < VLANS; v++) used[v] = v < n->count ? n->vlan[v].id : 0;
    reg_write(0x0A38, 0);
    reg_write(0x0A36, ALL_PORTS | CPU);           // forget where addresses were

    for (p = 0; p < PORTS; p++) {
        uint8_t bit = 1 << p;
        if ((ports_off ^ n->off) & bit) reg_write(0x2000 + ((uint16_t)p << 5), n->off & bit ? 0x1940 : 0x1340);
    }
    ports_off = n->off;
    put_text("network: VLANs ");
    put_hex(n->count);
    put_text(", ports off ");
    put_hex(n->off);
    put_char('\n');
}
