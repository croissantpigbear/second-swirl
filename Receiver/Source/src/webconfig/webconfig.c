/*
 * webconfig.c — the Wi-Fi settings page
 *
 * A very small web server. The browser loads one page (k_html), whose script then reads and changes the settings through the
 * /api/ addresses below. Changes are made in RAM (config_store.c) and reach flash only with Save. Tested on a PC against the
 * real lwIP: tests/test_webconfig.c.
 *
 * When PIN_MODE_BTN is held at boot:
 *   1. CYW43 starts as a WiFi access point "SecondSwirl" (open, no password)
 *   2. A DHCP server assigns the connecting host an IP (192.168.7.16+)
 *   3. An HTTP server on port 80 serves the config UI at http://192.168.7.1
 *
 * API endpoints (JSON):
 *   GET  /            — serve embedded HTML UI
 *   GET  /api/config  — return current global config as JSON
 *   POST /api/config  — apply global config from JSON body
 *   GET  /api/games   — return all game configs as JSON array
 *   POST /api/games   — upsert or delete a game config
 *   POST /api/save    — write config to flash
 *   GET  /api/recent  — the games played (storage/games.h), to pick from
 *   GET  /api/games/<hash> — one game, with its buttons
 *   POST /api/reboot  — save + watchdog reboot
 *
 * Bluetooth is never initialised in config mode — no CYW43 arch conflict.
 */

#include "webconfig.h"
#include "config_store.h"
#include "controller.h"
#include "config.h"

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "hardware/watchdog.h"

#include "lwip/tcp.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/ip4_addr.h"

#include "dhcpserver.h"
#include "storage/games.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

// ── Network config ─────────────────────────────────────────────────────────────
#define WIFI_SSID       "SecondSwirl"
#define WIFI_CHANNEL    6
#define HTTP_PORT       80
#define AP_IP_STR       "192.168.7.1"
#define AP_NM_STR       "255.255.255.0"

// ── Embedded HTML/JS UI ────────────────────────────────────────────────────────
// Served from flash — avoids any external file dependency.
// Uses fetch() to talk to /api/* — works in any browser on any OS.
static const char k_html[] =
"<!DOCTYPE html>"
"<html lang='en'>"
"<head>"
"<meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Second Swirl config</title>"
"<style>"
"body{font-family:monospace;max-width:900px;margin:40px auto;padding:0 20px;background:#1a1a1a;color:#e0e0e0}"
"h1{color:#f0a000}h2{color:#80c0ff;border-bottom:1px solid #444;padding-bottom:4px}"
"button{background:#333;color:#e0e0e0;border:1px solid #666;padding:6px 14px;cursor:pointer;margin:2px}"
"button:hover{background:#555}button.primary{background:#004080;border-color:#0080ff}"
"button.danger{background:#600;border-color:#f00}"
"input,select{background:#222;color:#e0e0e0;border:1px solid #555;padding:4px}"
"table{border-collapse:collapse;width:100%}td,th{border:1px solid #444;padding:6px 10px;text-align:left}"
"th{background:#2a2a2a}.status{padding:8px;background:#222;margin:8px 0;border-left:4px solid #f0a000}"
".ok{border-color:#0f0}.err{border-color:#f00}.section{background:#222;padding:16px;margin:12px 0;border-radius:4px}"
"label{display:inline-block;width:180px}"
"</style>"
"</head>"
"<body>"
"<h1>\xF0\x9F\x8C\x80 Second Swirl config</h1>"
"<p style='color:#888'>Firmware version " BT2MAPLE_VERSION_STRING "</p>"
"<div class='status' id='sts'>Loading config\xe2\x80\xa6</div>"
"<button class='primary' id='btn-save'>Save to Flash</button>"
"<button class='primary' id='btn-reboot'>Save &amp; Reboot</button>"
"<button id='btn-refresh'>Refresh</button>"
"<div class='section'><h2>Global Settings</h2>"
"<table>"
"<tr><th>Setting</th><th>Value</th><th>Notes</th></tr>"
"<tr><td><label>Deadzone inner (%)</label></td>"
"<td><input type='number' id='g-dz-inner' min='0' max='50' style='width:70px'></td>"
"<td>Stick &lt; this % = centre</td></tr>"
"<tr><td><label>Deadzone outer (%)</label></td>"
"<td><input type='number' id='g-dz-outer' min='51' max='100' style='width:70px'></td>"
"<td>Stick &gt; this % = full throw</td></tr>"
"<tr><td><label>Trigger threshold</label></td>"
"<td><input type='number' id='g-trig' min='0' max='255' style='width:70px'></td>"
"<td>Analogue trigger fires digital at this value (0\xe2\x80\x93" "255)</td></tr>"
"<tr><td><label>Rapid fire (Hz)</label></td>"
"<td><input type='number' id='g-rf-hz' min='1' max='30' style='width:70px'></td>"
"<td></td></tr>"
"<tr><td><label>Rapid fire mask</label></td>"
"<td><input type='text' id='g-rf-mask' style='width:70px'></td>"
"<td>DC button bitmask (C=1 B=2 A=4 Start=8 \xe2\x80\xa6)</td></tr>"
"<tr><td><label>Default mode</label></td>"
"<td><select id='g-mode'>"
"<option value='0'>0 \xe2\x80\x93 Standard</option>"
"<option value='1'>1 \xe2\x80\x93 Dual Analog</option>"
"<option value='2'>2 \xe2\x80\x93 Twin Stick</option>"
"<option value='3'>3 \xe2\x80\x93 Fight Stick</option>"
"<option value='4'>4 \xe2\x80\x93 Racing</option>"
"</select></td><td></td></tr>"
"<tr><td><label>Invert axes</label></td>"
"<td>LX<input type='checkbox' id='g-inv-lx'> "
"LY<input type='checkbox' id='g-inv-ly'> "
"RX<input type='checkbox' id='g-inv-rx'> "
"RY<input type='checkbox' id='g-inv-ry'></td><td></td></tr>"
"</table>"
"<button id='btn-apply-global'>Apply Global Settings</button>"
"</div>"
"<div class='section'><h2>Per-Game Settings</h2>"
"<p style='color:#888;font-size:12px'>Give a game its own starting bank, controller mode, buttons or stick fix. "
"The receiver uses them whenever that game starts.</p>"
"<div><label>Game:</label><select id='game-pick' style='min-width:240px;max-width:100%'></select></div>"
"<p style='color:#888;font-size:12px'>Games you have played with an SD card in the receiver, the latest first.</p>"
"<details><summary>Not in the list? Type its code</summary>"
"<input type='text' id='game-hash-input' placeholder='e.g. A1B2C3D4' style='width:120px'>"
"<button id='btn-load-game'>Load / Create</button></details>"
"<div id='game-editor' style='display:none;margin-top:16px'>"
"<table>"
"<tr><th>Field</th><th>Value</th></tr>"
"<tr><td>Name</td><td><input type='text' id='ge-name' maxlength='27' style='width:200px'></td></tr>"
"<tr><td>VMU Bank</td><td><select id='ge-bank'>"
"<option value='255'>No choice (starts in bank 0)</option>"
"<option value='0'>0</option><option value='1'>1</option><option value='2'>2</option>"
"<option value='3'>3</option><option value='4'>4</option><option value='5'>5</option>"
"<option value='6'>6</option><option value='7'>7</option><option value='8'>8</option>"
"<option value='9'>9</option></select></td></tr>"
"<tr><td>Controller Mode</td><td><select id='ge-mode'>"
"<option value='255'>Default (global)</option>"
"<option value='0'>0 \xe2\x80\x93 Standard</option>"
"<option value='1'>1 \xe2\x80\x93 Dual Analog</option>"
"<option value='2'>2 \xe2\x80\x93 Twin Stick</option>"
"<option value='3'>3 \xe2\x80\x93 Fight Stick</option>"
"<option value='4'>4 \xe2\x80\x93 Racing</option>"
"</select></td></tr>"
"<tr><td>Sonic Adventure stick fix</td><td><select id='ge-fix'>"
"<option value='0'>Automatic</option>"
"<option value='1'>Off</option>"
"<option value='2'>On</option>"
"</select></td></tr>"
"</table>"
"<p style='color:#888;font-size:12px'>Automatic: on for Sonic Adventure 1 and 2. "
"While playing: SELECT + d-pad down = off, up = on.</p>"
"<h3 style='color:#80c0ff;margin-top:16px'>Button Remap</h3>"
"<p style='color:#888;font-size:12px'>Map each Dreamcast button to a source input. "
"</p>"
"<table id='remap-table'><tr><th>DC Button</th><th>Source</th></tr></table>"
"<div style='margin-top:10px'>"
"<button id='btn-apply-game'>Apply Game Config</button>"
"<button id='btn-del-game' class='danger'>Delete Game Config</button>"
"</div></div>"
"<h3 style='color:#80c0ff;margin-top:20px'>Stored Games</h3>"
"<div id='games-list'>\xe2\x80\x94 loading \xe2\x80\xa6</div>"
"</div>"
"<script>"
"const SRC=['A','B','X','Y','L_SHOULDER','R_SHOULDER','L_TRIGGER','R_TRIGGER',"
"'SELECT','START','DPAD_UP','DPAD_DOWN','DPAD_LEFT','DPAD_RIGHT'];"
"const DC=['C','B','A','START','UP','DOWN','LEFT','RIGHT','Z','Y','X','D'];"
"function sts(msg,cls=''){const e=document.getElementById('sts');e.textContent=msg;e.className='status '+cls;}"
"async function api(path,method='GET',body=null){"
"const opts={method,headers:{'Content-Type':'application/json'}};"
"if(body)opts.body=JSON.stringify(body);"
"const r=await fetch(path,opts);"
"if(!r.ok)throw new Error(await r.text());"
"return r.json();}"
"async function loadGlobal(){"
"const g=await api('/api/config');"
"document.getElementById('g-dz-inner').value=g.deadzone_inner;"
"document.getElementById('g-dz-outer').value=g.deadzone_outer;"
"document.getElementById('g-trig').value=g.trigger_threshold;"
"document.getElementById('g-rf-hz').value=g.rapid_fire_hz;"
"document.getElementById('g-rf-mask').value=g.rapid_fire_mask;"
"document.getElementById('g-mode').value=g.default_ctrl_mode;"
"document.getElementById('g-inv-lx').checked=!!g.invert_lx;"
"document.getElementById('g-inv-ly').checked=!!g.invert_ly;"
"document.getElementById('g-inv-rx').checked=!!g.invert_rx;"
"document.getElementById('g-inv-ry').checked=!!g.invert_ry;}"
"async function loadGames(){"
"const games=await api('/api/games');"
"const div=document.getElementById('games-list');"
"if(!games.length){div.textContent='(no game configs stored)';return;}"
"let h='<table><tr><th>Name</th><th>Bank</th><th>Mode</th><th>Stick fix</th><th></th></tr>';"
"for(const g of games){"
"h+=`<tr><td>${g.name}</td><td>${g.vmu_bank===255?'0':g.vmu_bank}</td>`;"
"h+=`<td>${g.ctrl_mode===255?'default':g.ctrl_mode}</td><td>${['auto','off','on'][g.stick_fix]||'auto'}</td>`;"
"h+=`<td><button onclick='loadGame(\"${g.hash}\")'>Edit</button></td></tr>`;}"
"h+='</table>';div.innerHTML=h;}"
"let names={};"
"async function loadPlayed(){"
"const sel=document.getElementById('game-pick');const list=await api('/api/recent');names={};"
"sel.textContent='';"
"const o=document.createElement('option');o.value='';"
"o.textContent=list.length?'Choose a game\xe2\x80\xa6':'(none found on the SD card)';sel.appendChild(o);"
"for(const g of list){names[g.hash]=g.name;"
"const p=document.createElement('option');p.value=g.hash;p.textContent=g.name;sel.appendChild(p);}}"
"async function refresh(){try{await loadGlobal();await loadGames();await loadPlayed();sts('Ready','ok');}catch(e){sts('Error: '+e,'err');}}"
"function buildRemapTable(remap){"
"const t=document.getElementById('remap-table');"
"while(t.rows.length>1)t.deleteRow(1);"
"for(const slot of DC){"
"const row=t.insertRow();row.insertCell().textContent=slot;"
"const sel=document.createElement('select');sel.id='remap-'+slot;"
"const dopt=document.createElement('option');dopt.value=255;dopt.textContent='default';sel.appendChild(dopt);"
"for(let i=0;i<SRC.length;i++){"
"const o=document.createElement('option');o.value=i;o.textContent=SRC[i];sel.appendChild(o);}"
"if(remap&&remap[slot]!==undefined)sel.value=remap[slot];"
"row.insertCell().appendChild(sel);}}"
"let curHash=null;"
"async function loadGame(hash){"
"document.getElementById('game-hash-input').value=hash;"
"document.getElementById('game-pick').value=names[hash]?hash:'';"
"try{"
"const g=await api('/api/games/'+hash);"
"document.getElementById('ge-name').value=g.name||'';"
"document.getElementById('ge-bank').value=g.vmu_bank;"
"document.getElementById('ge-mode').value=g.ctrl_mode;"
"document.getElementById('ge-fix').value=g.stick_fix;"
"buildRemapTable(g.remap);"
"}catch(e){document.getElementById('ge-name').value=names[hash]||'';"
"document.getElementById('ge-fix').value=0;"
"document.getElementById('ge-bank').value=255;"
"document.getElementById('ge-mode').value=255;"
"buildRemapTable(null);}"
"document.getElementById('game-editor').style.display='block';"
"curHash=hash;}"
"document.getElementById('btn-refresh').addEventListener('click',refresh);"
"document.getElementById('btn-save').addEventListener('click',async()=>{"
"try{await api('/api/save','POST');sts('Saved to flash','ok');}catch(e){sts('Save failed: '+e,'err');}});"
"document.getElementById('btn-reboot').addEventListener('click',async()=>{"
"try{await api('/api/save','POST');sts('Rebooting\xe2\x80\xa6');fetch('/api/reboot',{method:'POST'}).catch(()=>{});}catch(e){sts('Error: '+e,'err');}});"
"document.getElementById('btn-apply-global').addEventListener('click',async()=>{"
"const body={"
"deadzone_inner:+document.getElementById('g-dz-inner').value,"
"deadzone_outer:+document.getElementById('g-dz-outer').value,"
"trigger_threshold:+document.getElementById('g-trig').value,"
"rapid_fire_hz:+document.getElementById('g-rf-hz').value,"
"rapid_fire_mask:+document.getElementById('g-rf-mask').value,"
"default_ctrl_mode:+document.getElementById('g-mode').value,"
"invert_lx:document.getElementById('g-inv-lx').checked?1:0,"
"invert_ly:document.getElementById('g-inv-ly').checked?1:0,"
"invert_rx:document.getElementById('g-inv-rx').checked?1:0,"
"invert_ry:document.getElementById('g-inv-ry').checked?1:0};"
"try{await api('/api/config','POST',body);sts('Applied. Press Save to Flash to keep it','ok');}catch(e){sts('Error: '+e,'err');}});"
"document.getElementById('game-pick').addEventListener('change',e=>{if(e.target.value)loadGame(e.target.value);"
"else{document.getElementById('game-editor').style.display='none';curHash=null;}});"
"document.getElementById('btn-load-game').addEventListener('click',()=>{"
"const h=document.getElementById('game-hash-input').value.trim().toUpperCase();"
"if(h)loadGame(h);});"
"document.getElementById('btn-apply-game').addEventListener('click',async()=>{"
"if(!curHash)return;"
"const remap={};"
"for(const slot of DC){const sel=document.getElementById('remap-'+slot);if(sel)remap[slot]=+sel.value;}"
"const body={hash:curHash,name:document.getElementById('ge-name').value||'Game_'+curHash,"
"vmu_bank:+document.getElementById('ge-bank').value,"
"ctrl_mode:+document.getElementById('ge-mode').value,"
"stick_fix:+document.getElementById('ge-fix').value,remap};"
"try{await api('/api/games','POST',body);sts('Applied. Press Save to Flash to keep it','ok');await loadGames();}catch(e){sts('Error: '+e,'err');}});"
"document.getElementById('btn-del-game').addEventListener('click',async()=>{"
"if(!curHash)return;"
"try{await api('/api/games','POST',{hash:curHash,delete:true});document.getElementById('game-editor').style.display='none';"
"curHash=null;sts('Deleted. Press Save to Flash to keep it that way','ok');await loadGames();}catch(e){sts('Error: '+e,'err');}});"
"buildRemapTable(null);refresh();"
"</script>"
"</body></html>";

// ── HTTP connections ──────────────────────────────────────────────────────────
// One request per connection. The browser opens one for everything it asks, and sometimes a few more that it never uses.
//
//   http_accept   a new connection gets one of the slots below (if all are taken, an unused one makes way)
//   http_recv     the request is gathered in buf until it is all there, then dispatch() works out the answer
//   http_pump     the answer goes out as fast as the network takes it: the page is larger than the network's buffers
//   http_sent     the browser has confirmed some of it: send more, or finish
//
// All of these are called by lwIP, one at a time (see webconfig_run).
#define MAX_HTTP_CONNS  4
#define CONN_BUF_SIZE   3584        // the request, and later an answer built from the settings (32 games take about 3.2 KB)
#define CONN_IDLE_POLLS 10          // give up on a connection that has been silent for this many polls (one second each)

typedef struct {
    struct tcp_pcb *pcb;            // NULL = slot free
    char        buf[CONN_BUF_SIZE];
    int         len;                // of the request so far
    bool        answered;
    char        hdr[192];           // the answer: its headers, then body_len bytes from body
    int         hdr_len, hdr_sent;
    const char *body;
    int         body_len, body_sent;
    int         unconfirmed;        // sent, but not yet confirmed by the browser
    int         idle;
} http_conn_t;

static http_conn_t s_conns[MAX_HTTP_CONNS];
static bool        s_reboot;        // asked for: done by the main loop once the answer has gone

// ── Minimal JSON helpers ───────────────────────────────────────────────────────
// Just enough for what our own page sends: find "key": in the text and read what follows. Not a real JSON parser.
// Return integer value of key in flat JSON object (returns def if not found)
static int json_int(const char *json, const char *key, int def) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *p = strstr(json, search);
    if (!p) return def;
    p += strlen(search);
    while (*p == ' ' || *p == ':') p++;
    if (*p == '"') { p++; } // skip string quotes for bool-as-string
    return (int)strtol(p, NULL, 10);
}

// Return 1/0 for a JSON boolean key
static int json_bool(const char *json, const char *key, int def) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *p = strstr(json, search);
    if (!p) return def;
    p += strlen(search);
    while (*p == ' ' || *p == ':') p++;
    if (*p == 't') return 1;
    if (*p == 'f') return 0;
    return (int)strtol(p, NULL, 10);
}

static bool json_key_exists(const char *json, const char *key) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    return strstr(json, search) != NULL;
}

// Copy string value of key into out (max out_len-1 chars, NUL-terminated)
static void json_str(const char *json, const char *key, char *out, size_t out_len) {
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *p = strstr(json, search);
    if (!p) { out[0] = '\0'; return; }
    p += strlen(search);
    while (*p == ' ' || *p == ':') p++;
    if (*p != '"') { out[0] = '\0'; return; }
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i < out_len - 1) out[i++] = *p++;
    out[i] = '\0';
}

// ── Answers ───────────────────────────────────────────────────────────────────
// Set the answer; http_pump() sends it. `body` must stay where it is until then: a constant, or conn->buf.
static void answer(http_conn_t *c, int status, const char *type, const char *body, int len) {
    const char *word = status == 200 ? "OK" : status == 404 ? "Not Found" : status == 400 ? "Bad Request" :
                       status == 413 ? "Too Large" : "Not Possible";
    c->hdr_len = snprintf(c->hdr, sizeof(c->hdr),
                          "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %d\r\n"
                          "Cache-Control: no-store\r\nConnection: close\r\n\r\n", status, word, type, len);
    c->body = body;
    c->body_len = len;
    c->answered = true;
}
static void answer_text(http_conn_t *c, int status, const char *type, const char *body) {
    answer(c, status, type, body, (int)strlen(body));
}
static void answer_json(http_conn_t *c, int status, const char *json) { answer_text(c, status, "application/json", json); }
static void answer_ok(http_conn_t *c) { answer_json(c, 200, "{\"ok\":true}"); }

// ── Route handlers ─────────────────────────────────────────────────────────────
// The ones that build an answer do it in c->buf, over the request: they must have finished with the request by then.
static void route_get_config(http_conn_t *c) {
    global_cfg_t *g = config_global();
    snprintf(c->buf, sizeof(c->buf),
        "{\"deadzone_inner\":%u,\"deadzone_outer\":%u,"
        "\"trigger_threshold\":%u,\"rapid_fire_hz\":%u,"
        "\"rapid_fire_mask\":%u,\"default_ctrl_mode\":%u,"
        "\"invert_lx\":%u,\"invert_ly\":%u,"
        "\"invert_rx\":%u,\"invert_ry\":%u}",
        g->deadzone_inner, g->deadzone_outer,
        g->trigger_threshold, g->rapid_fire_hz,
        g->rapid_fire_mask, g->default_ctrl_mode,
        g->invert_lx, g->invert_ly,
        g->invert_rx, g->invert_ry);
    answer_json(c, 200, c->buf);
}

static void route_post_config(http_conn_t *c, const char *body) {
    global_cfg_t *g = config_global();
    int v;
    v = json_int(body, "deadzone_inner",    (int)g->deadzone_inner);
    if (v >= 0 && v <= 50)   g->deadzone_inner = (uint8_t)v;
    v = json_int(body, "deadzone_outer",    (int)g->deadzone_outer);
    if (v >= 51 && v <= 100) g->deadzone_outer = (uint8_t)v;
    v = json_int(body, "trigger_threshold", (int)g->trigger_threshold);
    if (v >= 0 && v <= 255)  g->trigger_threshold = (uint8_t)v;
    v = json_int(body, "rapid_fire_hz",     (int)g->rapid_fire_hz);
    if (v >= 1 && v <= 30)   g->rapid_fire_hz = (uint8_t)v;
    v = json_int(body, "rapid_fire_mask",   (int)g->rapid_fire_mask);
    g->rapid_fire_mask = (uint16_t)v;
    v = json_int(body, "default_ctrl_mode", (int)g->default_ctrl_mode);
    if (v >= 0 && v < (int)CTRL_MODE_COUNT) g->default_ctrl_mode = (uint8_t)v;
    g->invert_lx = (uint8_t)json_bool(body, "invert_lx", (int)g->invert_lx);
    g->invert_ly = (uint8_t)json_bool(body, "invert_ly", (int)g->invert_ly);
    g->invert_rx = (uint8_t)json_bool(body, "invert_rx", (int)g->invert_rx);
    g->invert_ry = (uint8_t)json_bool(body, "invert_ry", (int)g->invert_ry);
    answer_ok(c);
}

// The list of games (without their buttons: the page asks for those game by game)
static void route_get_games(http_conn_t *c) {
    size_t pos = 0;
    c->buf[pos++] = '[';
    for (int i = 0; i < MAX_GAME_CFGS; i++) {
        game_cfg_t *gc = config_game_slot((uint8_t)i);
        if (!(gc->flags & 1)) continue;
        int n = snprintf(c->buf + pos, sizeof(c->buf) - pos - 2, "%s{\"hash\":\"%08lX\",\"name\":\"%.27s\",\"vmu_bank\":%u,\"ctrl_mode\":%u,\"stick_fix\":%u}",
                         pos > 1 ? "," : "", (unsigned long)gc->hash, gc->name, (unsigned)gc->vmu_bank, (unsigned)gc->ctrl_mode, (unsigned)gc->stick_fix);
        if (n < 0 || (size_t)n >= sizeof(c->buf) - pos - 2) break;      // no room for this one: leave it out whole
        pos += (size_t)n;
    }
    c->buf[pos++] = ']';
    answer(c, 200, "application/json", c->buf, (int)pos);
}

// The games played, for the page's list: read from the card before the network starts (webconfig_run)
static game_entry_t s_played[GAMES_MAX];
static int          s_played_n;

static void route_get_recent(http_conn_t *c) {
    size_t pos = 0;
    c->buf[pos++] = '[';
    for (int i = 0; i < s_played_n; i++) {
        int n = snprintf(c->buf + pos, sizeof(c->buf) - pos - 2, "%s{\"hash\":\"%08lX\",\"name\":\"%s\"}",
                         i ? "," : "", (unsigned long)s_played[i].hash, s_played[i].name);
        if (n < 0 || (size_t)n >= sizeof(c->buf) - pos - 2) break;
        pos += (size_t)n;
    }
    c->buf[pos++] = ']';
    answer(c, 200, "application/json", c->buf, (int)pos);
}

static void route_get_game(http_conn_t *c, const char *hash_str) {
    game_cfg_t *gc = config_game_by_hash((uint32_t)strtoul(hash_str, NULL, 16));
    if (!gc) { answer_json(c, 404, "{\"error\":\"not found\"}"); return; }
    size_t pos = (size_t)snprintf(c->buf, sizeof(c->buf), "{\"hash\":\"%08lX\",\"name\":\"%.27s\",\"vmu_bank\":%u,\"ctrl_mode\":%u,\"stick_fix\":%u,\"remap\":{",
                                  (unsigned long)gc->hash, gc->name, (unsigned)gc->vmu_bank, (unsigned)gc->ctrl_mode, (unsigned)gc->stick_fix);
    for (int s = 0; s < DC_NUM_BUTTONS; s++)                            // about 400 bytes in all: always fits
        pos += (size_t)snprintf(c->buf + pos, sizeof(c->buf) - pos, "%s\"%s\":%u", s ? "," : "", k_dc_slot_names[s], (unsigned)gc->btn_remap[s]);
    snprintf(c->buf + pos, sizeof(c->buf) - pos, "}}");
    answer_json(c, 200, c->buf);
}

static void route_post_games(http_conn_t *c, const char *body) {
    char hash_str[16];
    json_str(body, "hash", hash_str, sizeof(hash_str));
    uint32_t hash = (uint32_t)strtoul(hash_str, NULL, 16);
    if (!hash) { answer_json(c, 400, "{\"error\":\"no game hash\"}"); return; }

    if (json_key_exists(body, "delete") && json_bool(body, "delete", 0)) {
        config_game_delete(hash);
        answer_ok(c);
        return;
    }

    game_cfg_t *gc = config_game_alloc(hash);
    if (!gc) { answer_json(c, 507, "{\"error\":\"no free slots\"}"); return; }

    char name[sizeof(gc->name)];
    json_str(body, "name", name, sizeof(name));
    if (name[0]) {
        games_clean_name(name);                     // it goes back out inside JSON and HTML
        memcpy(gc->name, name, sizeof(gc->name));
    }

    gc->vmu_bank  = (uint8_t)json_int(body, "vmu_bank",  (int)gc->vmu_bank);
    gc->ctrl_mode = (uint8_t)json_int(body, "ctrl_mode", (int)gc->ctrl_mode);

    int fix = json_int(body, "stick_fix", (int)gc->stick_fix);
    if (fix >= STICK_FIX_AUTO && fix <= STICK_FIX_ON) gc->stick_fix = (uint8_t)fix;

    const char *remap = strstr(body, "\"remap\"");
    if (remap) remap = strchr(remap, '{');
    for (int s = 0; remap && s < DC_NUM_BUTTONS; s++) {
        int val = json_int(remap, k_dc_slot_names[s], -1);
        if (val >= 0) gc->btn_remap[s] = (uint8_t)val;
    }
    answer_ok(c);
}

// ── Request dispatch ──────────────────────────────────────────────────────────
static void dispatch(http_conn_t *c, const char *method, const char *path, const char *body) {
    printf("[webconfig] %s %s\n", method, path);
    bool get = !strcmp(method, "GET"), post = !strcmp(method, "POST");

    if (get && !strcmp(path, "/"))                          answer(c, 200, "text/html; charset=utf-8", k_html, (int)sizeof(k_html) - 1);
    else if (get && !strcmp(path, "/api/config"))           route_get_config(c);
    else if (post && !strcmp(path, "/api/config"))          route_post_config(c, body);
    else if (get && !strcmp(path, "/api/games"))            route_get_games(c);
    else if (get && !strcmp(path, "/api/recent"))           route_get_recent(c);
    else if (get && !strncmp(path, "/api/games/", 11))      route_get_game(c, path + 11);
    else if (post && !strcmp(path, "/api/games"))           route_post_games(c, body);
    else if (post && !strcmp(path, "/api/save"))            { config_store_save(); answer_ok(c); }
    else if (post && !strcmp(path, "/api/reboot"))          { config_store_save(); answer_ok(c); s_reboot = true; }
    else                                                    answer_text(c, 404, "text/plain", "Not Found");
}

// ── lwIP TCP callbacks ────────────────────────────────────────────────────────

// Finish with a connection and free its slot. Returns what the calling callback must return to lwIP.
static err_t http_close(http_conn_t *c) {
    struct tcp_pcb *pcb = c->pcb;
    c->pcb = NULL;
    tcp_arg(pcb, NULL);
    tcp_recv(pcb, NULL);
    tcp_sent(pcb, NULL);
    tcp_err(pcb, NULL);
    tcp_poll(pcb, NULL, 0);
    if (tcp_close(pcb) == ERR_OK) return ERR_OK;
    tcp_abort(pcb);
    return ERR_ABRT;
}

// Hand the network as much of the answer as it has room for. More goes from http_sent(), or http_poll() if it had no room at all.
static void http_pump(http_conn_t *c) {
    while (c->answered) {
        bool in_hdr = c->hdr_sent < c->hdr_len;
        const char *from = in_hdr ? c->hdr + c->hdr_sent : c->body + c->body_sent;
        int left = in_hdr ? c->hdr_len - c->hdr_sent : c->body_len - c->body_sent;
        int room = (int)tcp_sndbuf(c->pcb);
        int n = left < room ? left : room;
        if (n > TCP_MSS) n = TCP_MSS;
        if (n <= 0 || tcp_write(c->pcb, from, (u16_t)n, TCP_WRITE_FLAG_COPY) != ERR_OK) break;
        if (in_hdr) c->hdr_sent += n; else c->body_sent += n;
        c->unconfirmed += n;
    }
    tcp_output(c->pcb);
}

static err_t http_sent(void *arg, struct tcp_pcb *pcb, u16_t len) {
    http_conn_t *c = (http_conn_t *)arg;
    c->idle = 0;
    c->unconfirmed -= len;
    if (c->answered && c->unconfirmed <= 0 && c->hdr_sent == c->hdr_len && c->body_sent == c->body_len)
        return http_close(c);                               // all of it has arrived
    http_pump(c);
    return ERR_OK;
}

static err_t http_poll(void *arg, struct tcp_pcb *pcb) {
    http_conn_t *c = (http_conn_t *)arg;
    if (++c->idle > CONN_IDLE_POLLS) return http_close(c);
    if (c->answered) http_pump(c);
    return ERR_OK;
}

static void http_err(void *arg, err_t err) {
    http_conn_t *c = (http_conn_t *)arg;
    if (c) c->pcb = NULL;                                   // lwIP has already thrown the connection away
}

static err_t http_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
    http_conn_t *c = (http_conn_t *)arg;
    if (!p) return http_close(c);                           // the browser closed it
    c->idle = 0;
    tcp_recved(pcb, p->tot_len);
    if (c->answered) { pbuf_free(p); return ERR_OK; }       // one request each: ignore anything after it

    bool fits = c->len + (int)p->tot_len < (int)sizeof(c->buf);
    if (fits) {
        pbuf_copy_partial(p, c->buf + c->len, p->tot_len, 0);
        c->len += p->tot_len;
        c->buf[c->len] = '\0';
    }
    pbuf_free(p);
    if (!fits) {
        answer_text(c, 413, "text/plain", "Too large");
        http_pump(c);
        return ERR_OK;
    }

    char *body = strstr(c->buf, "\r\n\r\n");
    if (!body) return ERR_OK;                               // headers not complete yet
    body += 4;
    const char *cl = strstr(c->buf, "Content-Length:");
    if (!cl) cl = strstr(c->buf, "content-length:");
    int want = cl && cl < body ? atoi(cl + 15) : 0;
    if (c->buf + c->len - body < want) return ERR_OK;       // nor the body

    // Parse request line: METHOD PATH HTTP/1.x
    char method[8] = {0};
    char path[128] = {0};
    sscanf(c->buf, "%7s %127s", method, path);
    dispatch(c, method, path, body);
    http_pump(c);
    return ERR_OK;
}

// A free slot. If there is none, a connection on which nothing was ever asked makes way: browsers open those just in case.
static http_conn_t *conn_alloc(void) {
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < MAX_HTTP_CONNS; i++) {
            http_conn_t *c = &s_conns[i];
            if (c->pcb && pass == 1 && c->len == 0) tcp_abort(c->pcb);      // http_err() then frees the slot
            if (!c->pcb) { memset(c, 0, sizeof(*c)); return c; }
        }
    return NULL;
}

static err_t http_accept(void *arg, struct tcp_pcb *newpcb, err_t err) {
    if (err != ERR_OK || !newpcb) return ERR_VAL;
    http_conn_t *c = conn_alloc();
    if (!c) {
        tcp_abort(newpcb);                                  // all busy: the browser tries again
        return ERR_ABRT;
    }
    c->pcb = newpcb;
    tcp_arg(newpcb, c);
    tcp_recv(newpcb, http_recv);
    tcp_sent(newpcb, http_sent);
    tcp_err(newpcb, http_err);
    tcp_poll(newpcb, http_poll, 2);                         // every second (lwIP counts in half seconds)
    return ERR_OK;
}

// ── Entry point ───────────────────────────────────────────────────────────────
void __attribute__((noreturn)) webconfig_run(bool sd_available) {
    printf("[webconfig] entering config mode\n");
    s_played_n = sd_available ? games_list(s_played, GAMES_MAX) : 0;

    // Wi-Fi and lwIP then run from a background interrupt (the same wireless library as in normal use), which calls the http_...
    // and dhcp_... functions. So everything below that touches lwIP does it between lwip_begin and lwip_end.
    if (cyw43_arch_init()) {
        printf("[webconfig] CYW43 init failed — halting\n");
        for (;;) tight_loop_contents();
    }

    // Create open WiFi AP
    cyw43_arch_enable_ap_mode(WIFI_SSID, NULL, CYW43_AUTH_OPEN);
    printf("[webconfig] WiFi AP '%s' started\n", WIFI_SSID);

    cyw43_arch_lwip_begin();
    // Configure static IP on the AP netif
    ip4_addr_t ip, nm, gw;
    ip4addr_aton(AP_IP_STR, &ip);
    ip4addr_aton(AP_NM_STR, &nm);
    ip4_addr_copy(gw, ip);

    netif_set_ipaddr(netif_default, &ip);
    netif_set_netmask(netif_default, &nm);
    netif_set_gw(netif_default, &gw);

    // Start DHCP server to hand out addresses to connecting clients
    ip_addr_t lwip_ip, lwip_nm;
    ip_addr_copy_from_ip4(lwip_ip, ip);
    ip_addr_copy_from_ip4(lwip_nm, nm);
    static dhcp_server_t dhcp;
    dhcp_server_init(&dhcp, &lwip_ip, &lwip_nm);

    // Start TCP HTTP listener
    struct tcp_pcb *listen_pcb = tcp_new_ip_type(IPADDR_TYPE_ANY);
    if (!listen_pcb) {
        printf("[webconfig] tcp_new failed\n");
        for (;;) tight_loop_contents();
    }
    tcp_bind(listen_pcb, IP_ANY_TYPE, HTTP_PORT);
    listen_pcb = tcp_listen_with_backlog(listen_pcb, 4);
    tcp_accept(listen_pcb, http_accept);
    cyw43_arch_lwip_end();

    printf("[webconfig] HTTP server running at http://%s\n", AP_IP_STR);
    printf("[webconfig] Connect to WiFi '%s' then open a browser\n", WIFI_SSID);

    // Blink LED slowly to indicate config mode
    bool led = false;
    uint32_t last_blink = to_ms_since_boot(get_absolute_time());

    uint32_t reboot_from = 0;
    while (true) {
        cyw43_arch_poll();                          // nothing to do with the background kind; kept in case that changes

        uint32_t now = to_ms_since_boot(get_absolute_time());
        if (now - last_blink >= 1000) {
            led = !led;
            cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, led);
            last_blink = now;
        }
        if (s_reboot && !reboot_from) reboot_from = now | 1u;
        if (reboot_from && now - reboot_from >= 500)    // time for the answer to reach the browser
            watchdog_reboot(0, 0, 0);

        sleep_ms(1);
    }
}
