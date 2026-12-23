/**
 * test_webconfig.c
 *
 * The Wi-Fi settings page: the real web server and DHCP server (src/webconfig/) on the real lwIP with the firmware's own
 * settings (src/lwipopts.h). The test is the phone: it asks for an address, loads the page, and does what the page's script does.
 *
 *   make test_webconfig LWIP=/path/to/pico-sdk/lib/lwip
 */
#define BT2MAPLE_VERSION_STRING "2026.12.23"
#include "../src/webconfig/webconfig.c"
#include "lwip/init.h"
#include "lwip/udp.h"
#include "lwip/timeouts.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- stand-ins ---- */
static uint32_t now;
u32_t sys_now(void) { return now; }
absolute_time_t get_absolute_time(void) { return (uint64_t)now * 1000u; }
uint32_t to_ms_since_boot(absolute_time_t t) { return (uint32_t)(t / 1000u); }
void sleep_ms(uint32_t ms) { (void)ms; }
void tight_loop_contents(void) {}
int cyw43_arch_init(void) { return 0; }
void cyw43_arch_enable_ap_mode(const char *s, const char *p, unsigned a) { (void)s; (void)p; (void)a; }
void cyw43_arch_poll(void) {}
void cyw43_arch_lwip_begin(void) {}
void cyw43_arch_lwip_end(void) {}
void cyw43_arch_gpio_put(unsigned p, int v) { (void)p; (void)v; }
static int reboots;
void watchdog_reboot(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; reboots++; }
/* the settings, in RAM */
static global_cfg_t g_glob; static game_cfg_t g_games[MAX_GAME_CFGS]; static int flash_saves;
const char *const k_dc_slot_names[DC_NUM_BUTTONS] = { "C", "B", "A", "START", "UP", "DOWN", "LEFT", "RIGHT", "Z", "Y", "X", "D" };
void config_store_save(void) { flash_saves++; }
global_cfg_t *config_global(void) { return &g_glob; }
game_cfg_t *config_game_by_hash(uint32_t h) { for (int i = 0; i < MAX_GAME_CFGS; i++) if (h && (g_games[i].flags & 1) && g_games[i].hash == h) return &g_games[i]; return NULL; }
game_cfg_t *config_game_slot(uint8_t i) { return i < MAX_GAME_CFGS ? &g_games[i] : NULL; }
game_cfg_t *config_game_alloc(uint32_t h)
{
    game_cfg_t *g = config_game_by_hash(h);
    for (int i = 0; !g && i < MAX_GAME_CFGS; i++)
        if (!(g_games[i].flags & 1)) { g = &g_games[i]; memset(g, 0, sizeof(*g)); g->hash = h; g->flags = 1; g->vmu_bank = g->ctrl_mode = 0xFF; memset(g->btn_remap, 0xFF, 12); }
    return g;
}
void config_game_delete(uint32_t h) { game_cfg_t *g = config_game_by_hash(h); if (g) memset(g, 0, sizeof(*g)); }

void games_clean_name(char *n) { for (; *n; n++) if (strchr("\"\\<>&", *n) || *n < 32) *n = ' '; }
int games_list(game_entry_t *o, int max) { (void)o; (void)max; return 0; }

static struct netif *lo;
static void run(int ms) { for (int i = 0; i < ms; i++) { now++; netif_poll(lo); sys_check_timeouts(); } }

/* ---- the browser: one connection per request, as "Connection: close" makes it ---- */
static char  rx[65536]; static int rx_len; static bool rx_closed, rx_error, connected;
static const char *tx; static int tx_chunk;
static err_t c_recv(void *a, struct tcp_pcb *p, struct pbuf *b, err_t e)
{
    (void)a; (void)e;
    if (!b) { rx_closed = true; tcp_recv(p, NULL); tcp_err(p, NULL); tcp_close(p); return ERR_OK; }
    if (rx_len + b->tot_len < (int)sizeof(rx)) { pbuf_copy_partial(b, rx + rx_len, b->tot_len, 0); rx_len += b->tot_len; rx[rx_len] = 0; }
    tcp_recved(p, b->tot_len); pbuf_free(b);
    return ERR_OK;
}
static void c_err(void *a, err_t e) { (void)a; (void)e; rx_error = true; }
static err_t c_send_more(struct tcp_pcb *p)
{
    int n = (int)strlen(tx); if (tx_chunk && n > tx_chunk) n = tx_chunk;
    if (n && tcp_write(p, tx, (u16_t)n, TCP_WRITE_FLAG_COPY) == ERR_OK) { tx += n; tcp_output(p); }
    return ERR_OK;
}
static err_t c_sent(void *a, struct tcp_pcb *p, u16_t n) { (void)a; (void)n; return c_send_more(p); }
static err_t c_conn(void *a, struct tcp_pcb *p, err_t e) { (void)a; (void)e; connected = true; return c_send_more(p); }
static ip_addr_t server;
/* returns the status (0: no proper answer), and the body in *body */
static int http(const char *method, const char *path, const char *json, const char **body)
{
    static char req[8192];
    /* headers as long as a real phone browser's */
    snprintf(req, sizeof(req), "%s %s HTTP/1.1\r\nHost: 192.168.7.1\r\nConnection: keep-alive\r\nContent-Length: %d\r\n"
             "User-Agent: Mozilla/5.0 (Linux; Android 10; K) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/143.0.0.0 Mobile Safari/537.36\r\n"
             "Content-Type: application/json\r\nAccept: */*\r\nOrigin: http://192.168.7.1\r\nReferer: http://192.168.7.1/\r\n"
             "Accept-Encoding: gzip, deflate\r\nAccept-Language: en-GB,en-US;q=0.9,en;q=0.8\r\nX-Requested-With: com.android.browser\r\n"
             "Cookie: something=0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789\r\n\r\n%s",
             method, path, json ? (int)strlen(json) : 0, json ? json : "");
    tx = req; rx_len = 0; rx[0] = 0; rx_closed = rx_error = connected = false;
    struct tcp_pcb *p = tcp_new();
    if (!p) { printf("  (browser out of connections)\n"); return 0; }
    tcp_recv(p, c_recv); tcp_err(p, c_err); tcp_sent(p, c_sent);
    tcp_connect(p, &server, 80, c_conn);
    for (int i = 0; i < 8000 && !rx_closed && !rx_error; i++) run(1);
    if (!rx_closed && !rx_error) { tcp_recv(p, NULL); tcp_err(p, NULL); tcp_sent(p, NULL); tcp_abort(p); }
    const char *b = strstr(rx, "\r\n\r\n"), *cl = strstr(rx, "Content-Length:");
    if (!b || !cl || strncmp(rx, "HTTP/1.1 ", 9)) return 0;
    b += 4; if (body) *body = b;
    if ((int)(rx + rx_len - b) != atoi(cl + 15)) { printf("  %s %s: %d of %d bytes arrived\n", method, path, (int)(rx + rx_len - b), atoi(cl + 15)); return 0; }
    return atoi(rx + 9);
}

/* ---- the phone's DHCP ---- */
static uint8_t d_type, d_ip[4]; static int d_n;
static void d_recv(void *a, struct udp_pcb *p, struct pbuf *b, const ip_addr_t *f, u16_t port)
{
    (void)a; (void)p; (void)f; (void)port; uint8_t m[600]; int n = pbuf_copy_partial(b, m, sizeof(m), 0); pbuf_free(b);
    if (n < 243) return;
    d_n++; memcpy(d_ip, m + 16, 4); d_type = 0;
    for (int i = 240; i + 2 < n && m[i] != 255; ) { if (m[i] == 0) { i++; continue; } if (m[i] == 53) d_type = m[i + 2]; i += 2 + m[i + 1]; }
}
static void dhcp_say(struct udp_pcb *u, uint8_t type, uint8_t mac_end, const uint8_t want[4], int total)
{
    uint8_t m[600]; memset(m, 0, sizeof(m));
    m[0] = 1; m[1] = 1; m[2] = 6; m[4] = 0x12; m[28] = 2; m[33] = mac_end;
    m[236] = 0x63; m[237] = 0x82; m[238] = 0x53; m[239] = 0x63;
    int o = 240; m[o++] = 53; m[o++] = 1; m[o++] = type;
    if (want) { m[o++] = 50; m[o++] = 4; memcpy(m + o, want, 4); o += 4; }
    m[o++] = 55; m[o++] = 3; m[o++] = 1; m[o++] = 3; m[o++] = 6; m[o++] = 255;
    struct pbuf *b = pbuf_alloc(PBUF_TRANSPORT, (u16_t)total, PBUF_RAM);
    pbuf_take(b, m, (u16_t)total); d_type = 0; d_n = 0;
    udp_sendto(u, b, &server, 67); pbuf_free(b); run(20);
}

int main(void)
{
    lwip_init();
    lo = netif_list; netif_set_default(lo);
    ip4_addr_t ip, nm; ip4addr_aton("192.168.7.1", &ip); ip4addr_aton("255.255.255.0", &nm);
    netif_set_addr(lo, &ip, &nm, &ip); ip_addr_copy_from_ip4(server, ip);
    static dhcp_server_t dhcp; ip_addr_t lip, lnm; ip_addr_copy_from_ip4(lip, ip); ip_addr_copy_from_ip4(lnm, nm);
    dhcp_server_init(&dhcp, &lip, &lnm);
    struct tcp_pcb *l = tcp_new_ip_type(IPADDR_TYPE_ANY); tcp_bind(l, IP_ANY_TYPE, 80); l = tcp_listen_with_backlog(l, 4); tcp_accept(l, http_accept);
    g_glob.deadzone_inner = 10; g_glob.deadzone_outer = 95; g_glob.rapid_fire_hz = 10;

    printf("a phone gets an address (its requests are usually 300 bytes long)\n");
    struct udp_pcb *u = udp_new(); udp_bind(u, IP_ANY_TYPE, 68); udp_recv(u, d_recv, NULL);
    dhcp_say(u, 1, 0x11, NULL, 300); CHECK(d_type == 2 && d_ip[0] == 192 && d_ip[2] == 7 && d_ip[3] >= 17);
    uint8_t mine[4]; memcpy(mine, d_ip, 4);
    dhcp_say(u, 3, 0x11, mine, 300); CHECK(d_type == 5 && memcmp(d_ip, mine, 4) == 0);
    const uint8_t home[4] = { 192, 168, 1, 23 };
    dhcp_say(u, 3, 0x22, home, 300); CHECK(d_type == 6);        /* asks for its address from home: told no, so it asks again */
    dhcp_say(u, 1, 0x22, NULL, 548); CHECK(d_type == 2 && memcmp(d_ip, mine, 4) != 0);
    dhcp_say(u, 1, 0x33, NULL, 250); CHECK(d_type == 2);

    printf("the page loads whole\n");
    const char *b = "";
    CHECK(http("GET", "/", NULL, &b) == 200 && strstr(b, "</html>") && strstr(b, BT2MAPLE_VERSION_STRING));
    printf("its script reads the settings, changes them and saves, many times over\n");
    for (int i = 0; i < 12; i++)
    {
        CHECK(http("GET", "/api/config", NULL, &b) == 200 && strstr(b, "\"deadzone_outer\":95"));
        CHECK(http("GET", "/api/games", NULL, &b) == 200 && b[0] == '[');
        char j[400]; snprintf(j, sizeof(j), "{\"deadzone_inner\":%d,\"deadzone_outer\":95,\"trigger_threshold\":30,\"rapid_fire_hz\":10,\"rapid_fire_mask\":0,"
                              "\"default_ctrl_mode\":1,\"invert_lx\":0,\"invert_ly\":1,\"invert_rx\":0,\"invert_ry\":0}", 10 + i);
        CHECK(http("POST", "/api/config", j, &b) == 200);
        CHECK(g_glob.deadzone_inner == 10 + i && g_glob.default_ctrl_mode == 1 && g_glob.invert_ly == 1);
        CHECK(http("POST", "/api/save", NULL, &b) == 200 && flash_saves == i + 1);
    }
    printf("games: added, listed (all 32), read, changed, deleted; no room and nonsense are refused\n");
    for (int i = 0; i < 32; i++)
    {
        char j[600]; snprintf(j, sizeof(j), "{\"hash\":\"%08X\",\"name\":\"A game with a long name %02d\",\"vmu_bank\":3,\"ctrl_mode\":255,\"stick_fix\":1,\"remap\":"
                              "{\"C\":255,\"B\":0,\"A\":1,\"START\":255,\"UP\":255,\"DOWN\":255,\"LEFT\":255,\"RIGHT\":255,\"Z\":255,\"Y\":255,\"X\":255,\"D\":13}}", 0xA1000000u + i, i);
        tx_chunk = i % 3 == 0 ? 100 : 0;                        /* sometimes the request arrives in little pieces */
        CHECK(http("POST", "/api/games", j, &b) == 200);
    }
    tx_chunk = 0;
    CHECK(http("GET", "/api/games", NULL, &b) == 200 && strstr(b, "A100001F") && b[strlen(b) - 1] == ']');
    CHECK(http("GET", "/api/games/A1000005", NULL, &b) == 200 && strstr(b, "\"A\":1") && strstr(b, "\"D\":13") && strstr(b, "\"vmu_bank\":3"));
    CHECK(http("POST", "/api/games", "{\"hash\":\"B0000000\",\"name\":\"x\"}", &b) >= 400);
    CHECK(http("POST", "/api/games", "{\"hash\":\"A1000005\",\"delete\":true}", &b) == 200 && !config_game_by_hash(0xA1000005));
    CHECK(http("POST", "/api/games", "{\"hash\":\"B0000000\",\"name\":\"q\\\"<b>\",\"remap\":7}", &b) == 200);
    CHECK(http("GET", "/api/games/B0000000", NULL, &b) == 200 && !strchr(config_game_by_hash(0xB0000000)->name, '"') && !strchr(b, '<'));
    CHECK(http("GET", "/api/games/12345678", NULL, &b) == 404);
    CHECK(config_game_by_hash(0xA1000006)->stick_fix == STICK_FIX_OFF && config_game_by_hash(0xB0000000)->stick_fix == STICK_FIX_AUTO);
    CHECK(http("GET", "/api/games/A1000006", NULL, &b) == 200 && strstr(b, "\"stick_fix\":1"));
    CHECK(http("POST", "/api/games", "{\"hash\":\"A1000006\",\"stick_fix\":9}", &b) == 200 && config_game_by_hash(0xA1000006)->stick_fix == STICK_FIX_OFF);
    CHECK(http("GET", "/api/recent", NULL, &b) == 200 && strcmp(b, "[]") == 0);
    for (int i = 0; i < GAMES_MAX; i++) { s_played[i].hash = 0xC0000000u + (unsigned)i; snprintf(s_played[i].name, GAMES_NAME_MAX, "A game with a long name  %02d", i); }
    s_played_n = GAMES_MAX;
    CHECK(http("GET", "/api/recent", NULL, &b) == 200 && strstr(b, "\"C0000027\"") && b[strlen(b) - 1] == ']');
    CHECK(http("GET", "/favicon.ico", NULL, &b) == 404);

    printf("connections a browser opens and leaves empty don't lock it out\n");
    struct tcp_pcb *idle[8]; tx = "";
    for (int i = 0; i < 8; i++) { idle[i] = tcp_new(); CHECK(idle[i] != NULL); tcp_connect(idle[i], &server, 80, NULL); run(5); }
    CHECK(http("GET", "/", NULL, &b) == 200 && strstr(b, "</html>"));
    CHECK(http("GET", "/api/config", NULL, &b) == 200);

    printf("reboot: answered first, then done\n");
    int before = flash_saves;
    CHECK(http("POST", "/api/reboot", NULL, &b) == 200 && flash_saves == before + 1);

    printf("\ntest_webconfig: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
