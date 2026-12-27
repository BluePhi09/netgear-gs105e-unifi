#include "page.h"
#include "text.h"

static const __code char page[] =
    "HTTP/1.0 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\n\r\n"
    "<!DOCTYPE html><meta name=viewport content='width=device-width'><title>GS105Ev2</title>"
    "<style>body{font:16px system-ui;max-width:40em;margin:2em auto;padding:0 1em}td,th{padding:.3em .8em;text-align:right}</style>"
    "<h1>GS105Ev2</h1><p id=i></p><p id=v></p><p>UniFi controller <b id=c></b>: <b id=u></b> <button class=k onclick='ctl()'>Change</button></p><p id=w></p><table><thead><tr><th>Port<th>Link<th>Received<th>Sent<tbody id=p></table>"
    "<p><button class=k onclick=\"go('restart')\">Restart</button> <button onclick='pw()'>Password</button> <button class=k onclick=\"go('defaults')\">Reset settings</button> <button class=k onclick=\"go('bootloader')\">Install other firmware</button><p id=m>"
    "<script>let l;const $=i=>document.getElementById(i);"
    "async function u(){try{const s=await(await fetch('status')).json();"
    "$('i').textContent=s.ip+' \\u00b7 '+s.mac+' \\u00b7 up '+s.uptime+' s';"
    "l=s.serial.length>5;$('v').textContent='Firmware '+s.version+(s.serial&&' \\u00b7 Serial number '+s.serial);"
    "$('w').textContent=s.own_password?'':s.password?'The password is still the one from the label: the last six characters of the serial number.':'Set a password first. Until then nothing else can be changed here, and anyone in this network can set it.';document.querySelectorAll('.k').forEach(b=>b.hidden=!s.password);$('c').textContent=s.controller;$('u').textContent=s.unifi;"
    "$('p').innerHTML=s.ports.map((p,i)=>`<tr><td>${i+1}<td>${p.off?'off':p.up?p.speed+' Mbit/s':'\\u2013'}<td>${p.rx}<td>${p.tx}`).join('')}catch(e){}}"
    "async function post(w,h){$('m').textContent=await(await fetch(w,{method:'POST',headers:{'X-GS105E':'1',...h}})).text()}"
    "function ctl(){const a=prompt('IP address of the UniFi controller (0.0.0.0: find it by DHCP, else the gateway)',$('c').textContent);if(a)post('controller/'+a.trim())}"
    "function pw(){const a=prompt('New password for this page, 32 bytes at most.'+(l?' Empty: the last six characters of the serial number on the label.':'')+' The user name is root.');if(a!=null)post('password',{'X-Password':btoa(String.fromCharCode(...new TextEncoder().encode(a)))})}"
    "async function go(w){if(!confirm(w=='restart'?'Restart the switch?':w=='defaults'?'Forget the UniFi controller, its settings and the password? '+(l?'After that the password is the last six characters of the serial number on the label.':'After that a new password has to be set.'):'Go to the bootloader\\'s page for uploading firmware? It answers at this address, but only to computers in the same network as the switch. To come back here without an upload, switch it off and on.'))return;"
    "post(w)}"
    "u();setInterval(u,3000)</script>";

void page_out(void) __banked { out_text(page); }
