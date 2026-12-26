#include <string.h>
#include "http.h"
#include "hw.h"
#include "inform.h"
#include "net.h"
#include "settings.h"
#include "switch.h"
#include "text.h"

// GET /             the page
// GET /status       the ports as JSON
// POST /restart     POST /bootloader     POST /defaults
// POST /controller/192.168.1.10          where to report; 0.0.0.0 for automatic
// The POSTs need the header "X-GS105E: 1", which a page of another site cannot send. There is no login yet.

#define REQUEST_MAX 1024
#define ANSWER_MAX 3072

static __xdata uint8_t request[REQUEST_MAX + 1];
static __xdata uint16_t request_len;
static __xdata uint8_t answer[ANSWER_MAX];
static __xdata uint8_t todo;            // after the answer has gone: 1 restart, 2 to the bootloader
static __xdata uint32_t todo_since;

static const __code char page[] =
    "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\n\r\n"
    "<!DOCTYPE html><meta name=viewport content='width=device-width'><title>GS105Ev2</title>"
    "<style>body{font:16px system-ui;max-width:40em;margin:2em auto;padding:0 1em}td,th{padding:.3em .8em;text-align:right}</style>"
    "<h1>GS105Ev2</h1><p id=i></p><p>UniFi controller <b id=c></b>: <b id=u></b> <button onclick='ctl()'>Change</button></p><table><thead><tr><th>Port<th>Link<th>Received<th>Sent<tbody id=p></table>"
    "<p><button onclick=\"go('restart')\">Restart</button> <button onclick=\"go('defaults')\">Reset settings</button> <button onclick=\"go('bootloader')\">Install other firmware</button><p id=m>"
    "<script>const $=i=>document.getElementById(i);"
    "async function u(){try{const s=await(await fetch('status')).json();"
    "$('i').textContent=s.ip+' \\u00b7 '+s.mac+' \\u00b7 up '+s.uptime+' s';"
    "$('c').textContent=s.controller;$('u').textContent=s.unifi;"
    "$('p').innerHTML=s.ports.map((p,i)=>`<tr><td>${i+1}<td>${p.up?p.speed+' Mbit/s':'\\u2013'}<td>${p.rx}<td>${p.tx}`).join('')}catch(e){}}"
    "async function post(w){$('m').textContent=await(await fetch(w,{method:'POST',headers:{'X-GS105E':'1'}})).text()}"
    "function ctl(){const a=prompt('IP address of the UniFi controller (0.0.0.0: find it by DHCP, else the gateway)',$('c').textContent);if(a)post('controller/'+a.trim())}"
    "async function go(w){if(!confirm(w=='restart'?'Restart the switch?':w=='defaults'?'Forget the UniFi controller and the adoption?':'This firmware stops working, and the switch waits for a firmware file at 192.168.0.239 or its DHCP address. Continue?'))return;"
    "post(w)}"
    "u();setInterval(u,3000)</script>";

static void status(void)
{
    static __xdata link_t link;
    static __xdata uint16_t counter[4];
    static __xdata uint8_t controller[4];
    static const __code char *const __code words[] = {"starting", "no answer", "waiting for adoption", "connected", "refused"};
    uint8_t i;
    out_text("HTTP/1.0 200 OK\r\nContent-Type: application/json\r\nCache-Control: no-store\r\n\r\n{\"mac\":\"");
    out_mac(my_mac);
    out_text("\",\"ip\":\"");
    out_ip(my_ip);
    out_text(from_dhcp ? "\",\"dhcp\":true" : "\",\"dhcp\":false");
    out_text(",\"controller\":\"");
    inform_controller(controller);
    out_ip(controller);
    out_text("\",\"unifi\":\"");
    out_text(words[inform_result]);
    out_text(settings.adopted ? "\",\"adopted\":true" : "\",\"adopted\":false");
    out_text(",\"uptime\":");
    out_number(uptime);
    out_text(",\"ports\":[");
    for (i = 0; i < PORTS; i++) {
        port_link(i, &link);
        out_text(i ? ",{\"up\":" : "{\"up\":");
        out_text(link.up ? "true" : "false");
        out_text(",\"speed\":");
        out_number(link.speed);
        port_counter(i, MIB_IN_OCTETS, 4, counter);
        out_text(",\"rx\":");
        out_big(counter);
        port_counter(i, MIB_OUT_OCTETS, 4, counter);
        out_text(",\"tx\":");
        out_big(counter);
        out_text("}");
        time_poll();
    }
    out_text("]}");
}

static bool starts(const __xdata uint8_t *p, const __code char *with)
{
    while (*with)
        if (*p++ != *with++) return false;
    return true;
}

// Does the request have this line? `line` is in lower case and begins with the line feed before it.
static bool has(const __code char *line)
{
    const __xdata uint8_t *p;
    for (p = request; *p; p++) {
        const __xdata uint8_t *q = p;
        const __code char *l = line;
        while (*l) {
            uint8_t c = *q++;
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c != (uint8_t)*l) break;
            l++;
        }
        if (!*l) return true;
    }
    return false;
}

static void handle(void)
{
    if (starts(request, "GET / ")) out_text(page);
    else if (starts(request, "GET /status ")) status();
    else if (starts(request, "POST /restart ") || starts(request, "POST /bootloader ")) {
        if (!has("\nx-gs105e: 1")) out_text("HTTP/1.0 403 Forbidden\r\n\r\nheader missing");
        else {
            todo = request[6] == 'r' ? 1 : 2;
            todo_since = uptime;
            out_text("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nRestarting.");
        }
    } else if (starts(request, "POST /defaults ") || starts(request, "POST /controller/")) {
        if (!has("\nx-gs105e: 1")) out_text("HTTP/1.0 403 Forbidden\r\n\r\nheader missing");
        else if (request[6] == 'c' && !parse_ip(request + 17, settings.controller)) out_text("HTTP/1.0 400 Bad Request\r\n\r\nThat is not an IP address.");
        else {
            if (request[6] == 'd') {
                settings_defaults();
                network_apply(&settings.network);
            }
            else settings_save();
            inform_soon();
            out_text("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nSaved.");
        }
    } else out_text("HTTP/1.0 404 Not Found\r\n\r\nnot found");
    tcp_answer(answer, out - answer);
}

void http_open(void)
{
    request_len = 0;
    out_start(answer, ANSWER_MAX);
}

void http_data(const __xdata uint8_t *data, uint16_t len)
{
    if (len > REQUEST_MAX - request_len) {
        out_text("HTTP/1.0 431 Request Header Fields Too Large\r\n\r\n");
        tcp_answer(answer, out - answer);
        return;
    }
    memcpy(request + request_len, data, len);
    request_len += len;
    request[request_len] = 0;
    if (has("\r\n\r\n")) handle();
}

void http_poll(void)
{
    if (!todo || (!tcp_idle() && uptime - todo_since < 3)) return;
    put_text("restart asked for\n");
    if (todo == 1) restart();
    restart_to_bootloader();
}
