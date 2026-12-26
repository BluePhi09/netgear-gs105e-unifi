#include "guard.h"
#include "http.h"
#include <string.h>
#include "hw.h"
#include "inform.h"
#include "net.h"
#include "settings.h"
#include "switch.h"

void main(void)
{
    uint8_t i;
    bool known;
    time_start();
    put_text("\n\ngs105e-unifi " VERSION "\n");
    guard_start();
    known = switch_start();
    flash_read(FLASH_MAC, my_mac, 6);
    put_text("mac ");
    for (i = 0; i < 6; i++) put_hex(my_mac[i]);
    put_char('\n');
    if (!known) {
        put_text("not an RTL8367N: back to the bootloader\n");
        restart_to_bootloader();
    }
    settings_load();
    memset(everyone, 255, 6);
    network_start();
    network_apply(&settings.network);
    net_start();
    for (;;) {
        time_poll();
        net_poll();
        http_poll();
        inform_poll();
        button_poll();
        guard_poll();
    }
}
