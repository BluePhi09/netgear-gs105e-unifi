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
// POST /password                         X-Password: the new one in base64, or empty
// The POSTs need the header "X-GS105E: 1", which a page of another site cannot send. With a password set, everything needs
// it, as basic authentication with any user name.

#define REQUEST_MAX 2048
#define ANSWER_MAX 4096

static __xdata uint8_t request[REQUEST_MAX + 1];
static __xdata uint16_t request_len;
static __xdata uint8_t answer[ANSWER_MAX];
static __xdata uint8_t todo;            // after the answer has gone: 1 restart, 2 to the bootloader
static __xdata uint32_t todo_since;

static const __code char page[] =
    "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\n\r\n"
    "<!DOCTYPE html><meta name=viewport content='width=device-width'><title>GS105Ev2</title>"
    "<style>body{font:16px system-ui;max-width:40em;margin:2em auto;padding:0 1em}td,th{padding:.3em .8em;text-align:right}</style>"
    "<h1>GS105Ev2</h1><p id=i></p><p>UniFi controller <b id=c></b>: <b id=u></b> <button onclick='ctl()'>Change</button></p><p id=w></p><table><thead><tr><th>Port<th>Link<th>Received<th>Sent<tbody id=p></table>"
    "<p><button onclick=\"go('restart')\">Restart</button> <button onclick='pw()'>Password</button> <button onclick=\"go('defaults')\">Reset settings</button> <button onclick=\"go('bootloader')\">Install other firmware</button><p id=m>"
    "<script>const $=i=>document.getElementById(i);"
    "async function u(){try{const s=await(await fetch('status')).json();"
    "$('i').textContent=s.ip+' \\u00b7 '+s.mac+' \\u00b7 up '+s.uptime+' s';"
    "$('w').textContent=s.password?'':'No password is set: anyone in this network can change the switch.';$('c').textContent=s.controller;$('u').textContent=s.unifi;"
    "$('p').innerHTML=s.ports.map((p,i)=>`<tr><td>${i+1}<td>${p.off?'off':p.up?p.speed+' Mbit/s':'\\u2013'}<td>${p.rx}<td>${p.tx}`).join('')}catch(e){}}"
    "async function post(w,h){$('m').textContent=await(await fetch(w,{method:'POST',headers:{'X-GS105E':'1',...h}})).text()}"
    "function ctl(){const a=prompt('IP address of the UniFi controller (0.0.0.0: find it by DHCP, else the gateway)',$('c').textContent);if(a)post('controller/'+a.trim())}"
    "function pw(){const a=prompt('New password for this page, 32 bytes at most (empty: none). The user name does not matter.');if(a!=null)post('password',{'X-Password':btoa(String.fromCharCode(...new TextEncoder().encode(a)))})}"
    "async function go(w){if(!confirm(w=='restart'?'Restart the switch?':w=='defaults'?'Forget the UniFi controller, its settings and the password?':'Go to the page for uploading firmware, at 192.168.0.239 or the DHCP address? To come back here without an upload, switch it off and on.'))return;"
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
    out_text(settings.password[0] ? ",\"password\":true" : ",\"password\":false");
    out_text(",\"uptime\":");
    out_number(uptime);
    out_text(",\"ports\":[");
    for (i = 0; i < PORTS; i++) {
        port_link(i, &link);
        out_text(i ? ",{\"up\":" : "{\"up\":");
        out_text(link.up ? "true" : "false");
        out_text(settings.network.off >> i & 1 ? ",\"off\":true,\"speed\":" : ",\"off\":false,\"speed\":");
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

// What follows this in the request, or null. `line` is in lower case and begins with the line feed before it.
static const __xdata uint8_t *has(const __code char *line)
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
        if (!*l) return q;
    }
    return 0;
}

// Up to the first character that is not base64; false if there is more than fits.
static bool base64(const __xdata uint8_t *from, __xdata uint8_t *to, uint8_t size)
{
    uint16_t bits = 0;
    uint8_t have = 0, c;
    for (;; from++) {
        c = *from;
        if (c >= 'A' && c <= 'Z') c -= 'A';
        else if (c >= 'a' && c <= 'z') c -= 'a' - 26;
        else if (c >= '0' && c <= '9') c += 52 - '0';
        else if (c == '+') c = 62;
        else if (c == '/') c = 63;
        else break;
        bits = bits << 6 | c;
        have += 6;
        if (have < 8) continue;
        have -= 8;
        if (!--size) return false;
        *to++ = bits >> have;
    }
    *to = 0;
    return true;
}

static __xdata uint32_t closed_until;

// Has the request the password? One guess in two seconds.
static bool allowed(void)
{
    static __xdata uint8_t given[80], padded[PASSWORD];
    const __xdata uint8_t *p;
    uint8_t i, wrong = 0;
    if (!settings.password[0]) return true;
    p = has("\nauthorization: basic ");
    if (!p) return false;
    if (uptime < closed_until) return false;
    memset(padded, 0, PASSWORD);
    if (base64(p, given, sizeof given)) {
        for (i = 0; given[i] && given[i] != ':'; i++) {}
        if (given[i]) {
            p = given + i + 1;
            if (strlen((const char *)p) < PASSWORD) strcpy((char *)padded, (const char *)p);
        }
    }
    for (i = 0; i < PASSWORD; i++) wrong |= padded[i] ^ settings.password[i];
    if (!wrong) return true;
    closed_until = uptime + 2;
    return false;
}

static void set_password(void)
{
    static __xdata uint8_t given[PASSWORD];
    const __xdata uint8_t *p = has("\nx-password: ");
    memset(given, 0, PASSWORD);
    if (!p || !base64(p, given, PASSWORD)) {
        out_text("HTTP/1.0 400 Bad Request\r\n\r\nThat is too long.");
        return;
    }
    memset(settings.password, 0, PASSWORD);
    strcpy((char *)settings.password, (const char *)given);
    settings_save();
    out_text("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nSaved.");
}

static void handle(void)
{
    if (!allowed()) {
        out_text("HTTP/1.0 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"GS105Ev2\", charset=\"UTF-8\"\r\nContent-Type: text/plain\r\n\r\nThe password is wrong or missing.");
        tcp_answer(answer, out - answer);
        return;
    }
    if (starts(request, "GET / ")) out_text(page);
    else if (starts(request, "GET /status ")) status();
    else if (starts(request, "POST /restart ") || starts(request, "POST /bootloader ") || starts(request, "POST /defaults ")) {
        if (!has("\nx-gs105e: 1")) out_text("HTTP/1.0 403 Forbidden\r\n\r\nheader missing");
        else {
            if (request[6] == 'd') settings_defaults();
            todo = request[6] == 'b' ? 2 : 1;
            todo_since = uptime;
            out_text("HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\nRestarting.");
        }
    } else if (starts(request, "POST /password ") || starts(request, "POST /controller/")) {
        if (!has("\nx-gs105e: 1")) out_text("HTTP/1.0 403 Forbidden\r\n\r\nheader missing");
        else if (request[6] == 'p') set_password();
        else if (!parse_ip(request + 17, settings.controller)) out_text("HTTP/1.0 400 Bad Request\r\n\r\nThat is not an IP address.");
        else {
            settings_save();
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
    network_leave();
}
