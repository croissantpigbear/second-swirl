/* Fake Pico platform for the port's end-to-end test: PIO (with the real 32-instruction-per-block limit and state machine
 * claims), clock, GPIO, flash, the SD card and the OLED. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "maple_rx.pio.h"
#include "maple_tx.pio.h"
#include "storage/sd_card.h"
#include "storage/sd_paths.h"
#include "storage/vmu_file.h"
#include "storage/games.h"
#include "vmu_format.h"
#include "display/oled.h"
#include "fake_platform.h"

pio_hw_t host_pio_hw[3] = { { .index = 0 }, { .index = 1 }, { .index = 2 } };
uint8_t  host_flash_sector[FLASH_SECTOR_SIZE];
uint8_t  fp_tx[FP_TX_CAP];
size_t   fp_tx_n;
uint64_t fp_now_us;
int      fp_sd_loads, fp_sd_saves, fp_sd_creates, fp_oled_calls, fp_tx_on_rx_block;
uint8_t  fp_oled_last[192];
uint8_t  fp_panel[1024];
long     fp_oled_span_bytes;

static PIO rx_block, tx_block;
static uint rx_sm_id = 99, tx_sm_id = 99;
#define RXQ 70000
static uint32_t rxq[RXQ], script[RXQ];
static size_t head, tail, script_n;
static bool rx_running;     /* the RX state machine is enabled: frames the console sends now are decoded at once */
static uint32_t us_counter;

void fp_reset(void)
{
    head = tail = script_n = 0; fp_tx_n = 0; rx_running = false;
    fp_now_us = 100000000ull;                       /* 100 s after boot */
    fp_sd_loads = fp_sd_saves = fp_sd_creates = fp_oled_calls = fp_tx_on_rx_block = 0;
    fp_oled_span_bytes = 0;
    memset(host_flash_sector, 0xFF, sizeof(host_flash_sector));   /* blank flash: config_store_load uses defaults */
    for (int i = 0; i < 3; i++) { host_pio_hw[i].fdebug = 0; host_pio_hw[i].instr_used = 0; host_pio_hw[i].claimed = 0;
                                  memset((void *)host_pio_hw[i].sm, 0, sizeof(host_pio_hw[i].sm)); }
    rx_block = tx_block = NULL; rx_sm_id = tx_sm_id = 99;
}
void fp_set_rx_words(const uint32_t *w, size_t n)
{
    if (rx_running) { for (size_t i = 0; i < n; i++) rxq[tail++ % RXQ] = w[i]; return; }
    memcpy(script, w, n * 4); script_n = n;
}

/* ---- time / gpio / clocks / flash ---- */
uint32_t time_us_32(void) { return us_counter++; }
absolute_time_t get_absolute_time(void) { return fp_now_us; }
void tight_loop_contents(void) { if (tx_block) tx_block->fdebug |= 1u << (PIO_FDEBUG_TXSTALL_LSB + tx_sm_id); }
void sleep_ms(uint32_t ms) { fp_now_us += (uint64_t)ms * 1000u; }
void gpio_init(uint p) { (void)p; }
void gpio_set_dir(uint p, bool o) { (void)p; (void)o; }
void gpio_set_function(uint p, uint f) { (void)p; (void)f; }
void gpio_put(uint p, bool v) { (void)p; (void)v; }
void gpio_pull_up(uint p) { (void)p; }
bool gpio_get(uint p) { (void)p; return true; }
uint32_t gpio_get_all(void) { return 0xFFFFFFFFu; }
uint32_t clock_get_hz(clock_handle_t c) { (void)c; return 150000000u; }
void flash_range_erase(uint32_t off, size_t n) { (void)off; (void)n; }
void flash_range_program(uint32_t off, const uint8_t *d, size_t n) { (void)off; (void)d; (void)n; }

/* ---- pio ---- */
static const uint16_t rx_instr[24], tx_instr[30];
const pio_program_t maple_rx_program = { rx_instr, 24, -1 };      /* the real programs' lengths */
const pio_program_t maple_tx_program = { tx_instr, 30, -1 };

uint pio_add_program(PIO p, const pio_program_t *prog)
{
    if (p->instr_used + prog->length > 32)
    {
        fprintf(stderr, "pio_add_program: no program space in pio%d (%d used + %d)\n", p->index, p->instr_used, prog->length);
        abort();                                                  /* the SDK panics here too */
    }
    uint off = (uint)p->instr_used;
    p->instr_used += prog->length;
    return off;
}
void pio_sm_claim(PIO p, uint sm)
{
    if (p->claimed & (1u << sm)) { fprintf(stderr, "pio_sm_claim: pio%d sm%u already claimed\n", p->index, sm); abort(); }
    p->claimed |= 1u << sm;
}
void maple_rx_program_init(PIO p, uint sm, uint o, uint pin, float d)
{
    (void)o; (void)pin; (void)d;
    rx_block = p; rx_sm_id = sm;
    p->sm[sm].shiftctrl = (p->sm[sm].shiftctrl & ~0x1Fu) | 2u;   /* the Dreamwave init masks IN to 2 pins */
}
void maple_tx_program_init(PIO p, uint sm, uint o, uint pin, float d) { (void)o; (void)pin; (void)d; tx_block = p; tx_sm_id = sm; }
void pio_sm_set_enabled(PIO p, uint sm, bool en)
{
    if (p == rx_block && sm == rx_sm_id)
        rx_running = en;
    if (p == rx_block && sm == rx_sm_id && en)
    {
        p->fdebug &= ~(1u << (PIO_FDEBUG_RXSTALL_LSB + sm));
        for (size_t i = 0; i < script_n; i++) rxq[tail++ % RXQ] = script[i];
        script_n = 0;
    }
}
void pio_sm_restart(PIO p, uint sm) { (void)p; (void)sm; }
void pio_sm_clear_fifos(PIO p, uint sm) { if (p == rx_block && sm == rx_sm_id) head = tail = 0; }
void pio_sm_exec(PIO p, uint sm, uint i) { (void)p; (void)sm; (void)i; }
uint pio_encode_jmp(uint a) { return a; }
bool pio_sm_is_rx_fifo_empty(PIO p, uint sm) { (void)p; (void)sm; return head == tail; }
uint32_t pio_sm_get(PIO p, uint sm) { (void)p; (void)sm; return rxq[head++ % RXQ]; }
void pio_sm_put_blocking(PIO p, uint sm, uint32_t d)
{
    if (p != tx_block || sm != tx_sm_id) fp_tx_on_rx_block++;
    if (d & 0x00FFFFFFu) { fprintf(stderr, "TX FIFO word was not byte<<24\n"); abort(); }
    if (fp_tx_n < FP_TX_CAP) fp_tx[fp_tx_n++] = (uint8_t)(d >> 24);
}
bool pio_sm_is_tx_fifo_empty(PIO p, uint sm) { (void)p; (void)sm; return true; }
void pio_sm_set_pins_with_mask(PIO p, uint sm, uint32_t v, uint32_t m) { (void)p; (void)sm; (void)v; (void)m; }
void pio_sm_set_pindirs_with_mask(PIO p, uint sm, uint32_t d, uint32_t m) { (void)p; (void)sm; (void)d; (void)m; }

/* ---- OLED (calls go only to the status screen now) ---- */
bool oled_init(void) { return true; }
bool oled_ready(void) { return true; }
const uint8_t *oled_glyph(char c) { (void)c; static const uint8_t g[5]; return g; }
void oled_clear(void) {}
void oled_show_status(const char *t) { (void)t; }
void oled_show_vmu(const uint8_t *px) { memcpy(fp_oled_last, px, 192); }   /* no longer called by the port */
/* the driver itself is tested against a model of the chip in test_screen.c; here the panel is just its RAM */
bool oled_write_span(uint8_t page, uint8_t col, const uint8_t *d, uint8_t len)
{
    if (page >= 8 || col >= 128 || col + len > 128) { fprintf(stderr, "oled_write_span out of range\n"); abort(); }
    fp_oled_calls++;
    fp_oled_span_bytes += len;
    memcpy(fp_panel + page * 128 + col, d, len);
    return true;
}

/* ---- SD card, with the project's real semantics ---- */
#define MAXF 128
static fp_file_t files[MAXF];
static int nfiles;
static bool mounted = true;
fp_file_t *fp_find_file(const char *n) { for (int i = 0; i < nfiles; i++) if (!strcmp(files[i].name, n)) return &files[i]; return NULL; }
/* folders: made by sd_mkdirs(), or implied by a file put there by the test */
#define MAXD 64
static char dirs[MAXD][128];
static int ndirs;
int fp_sd_renames;
int fp_flash_core_inits;
static bool dir_known(const char *d)
{
    for (int i = 0; i < ndirs; i++) if (!strcmp(dirs[i], d)) return true;
    return false;
}
static void add_dir(const char *d) { if (!dir_known(d) && ndirs < MAXD) snprintf(dirs[ndirs++], sizeof(dirs[0]), "%s", d); }
static void add_parents(const char *path)            /* "a/b/c.bin" -> "a", "a/b" */
{
    char p[128];
    snprintf(p, sizeof(p), "%s", path);
    for (char *c = p; *c; c++) if (*c == '/') { *c = 0; add_dir(p); *c = '/'; }
}
static bool parent_exists(const char *path)
{
    const char *sl = strrchr(path, '/');
    if (!sl) return true;
    char d[128];
    snprintf(d, sizeof(d), "%.*s", (int)(sl - path), path);
    return dir_known(d);
}
void fp_clear_files(void) { for (int i = 0; i < nfiles; i++) free(files[i].data); nfiles = 0; ndirs = 0; fp_sd_renames = 0; }
bool fp_dir_exists(const char *d) { return dir_known(d); }
static fp_file_t *new_file(const char *n)
{
    fp_file_t *f = &files[nfiles++];
    snprintf(f->name, sizeof(f->name), "%s", n);
    f->data = malloc(131072);
    return f;
}
void fp_put_file(const char *n, uint8_t (*fill)(int))
{
    fp_file_t *f = fp_find_file(n);
    if (!f) f = new_file(n);
    add_parents(n);
    for (int b = 0; b < 256; b++) memset(f->data + b * 512, fill(b), 512);
}
bool sd_init(void) { return mounted; }
static sd_event_t card_event;
void fp_card(bool in, bool another) { mounted = in; card_event = !in ? SD_EV_GONE : another ? SD_EV_NEW : SD_EV_BACK; }
sd_event_t sd_poll(uint32_t now) { (void)now; sd_event_t e = card_event; card_event = SD_EV_NONE; return e; }
vmu_file_result_t vmu_file_exists(const char *n) { return !mounted ? VMU_FILE_FAILED : fp_find_file(n) ? VMU_FILE_OK : VMU_FILE_MISSING; }
int vmu_file_has_saves(const char *n)
{
    if (!mounted) return -1;
    fp_file_t *f = fp_find_file(n);
    return f && vmu_has_saves(f->data);
}
char fp_recent[8][40]; int fp_recent_n;
bool games_note(uint32_t h, const char *name) { snprintf(fp_recent[fp_recent_n++ & 7], 40, "%08lX %s", (unsigned long)h, name); return true; }
bool sd_file_exists(const char *n) { return mounted && fp_find_file(n) != NULL; }
/* banks: src/storage/vmu_file.c is tested against real FatFS in test_vmu_file.c */
bool fp_sd_unreadable;
vmu_file_result_t vmu_file_load(uint8_t *buf, const char *n)
{
    if (!mounted) return VMU_FILE_FAILED;
    fp_sd_loads++;
    fp_file_t *f = fp_find_file(n);
    if (!f) return VMU_FILE_MISSING;
    if (fp_sd_unreadable) return VMU_FILE_FAILED;
    memcpy(buf, f->data, 131072);
    return VMU_FILE_OK;
}
bool vmu_file_save(const uint8_t *buf, const char *n)
{
    if (!mounted) return false;
    if (!parent_exists(n)) { fprintf(stderr, "[fake sd] save %s: no such folder\n", n); return false; }   /* FR_NO_PATH */
    fp_sd_saves++;
    fp_file_t *f = fp_find_file(n);
    if (!f) f = new_file(n);
    memcpy(f->data, buf, 131072);
    return true;
}

/* ---- the port's folder helpers (src/storage/sd_paths.c is tested against real FatFS in test_sd_paths.c) ---- */
bool sd_mkdirs(const char *d)
{
    if (!mounted || !d[0]) return false;
    char p[128];
    snprintf(p, sizeof(p), "%s/x", d);
    add_parents(p);
    return true;
}
bool sd_rename(const char *from, const char *to)
{
    if (!mounted || fp_find_file(to) || !parent_exists(to)) return false;
    fp_file_t *f = fp_find_file(from);
    if (!f) return false;
    snprintf(f->name, sizeof(f->name), "%s", to);
    fp_sd_renames++;
    return true;
}
/* the diagnostics log: kept as text so tests can read it back */
char fp_log_text[65536];
size_t fp_log_len;
int fp_log_restarts;
bool sd_append_text(const char *path, const char *text, size_t len, bool restart)
{
    (void)path;
    if (!mounted) return false;
    if (restart) { fp_log_len = 0; fp_log_restarts++; }
    if (fp_log_len + len >= sizeof(fp_log_text)) return false;
    memcpy(fp_log_text + fp_log_len, text, len);
    fp_log_len += len;
    fp_log_text[fp_log_len] = 0;
    return true;
}
bool sd_find_dir(const char *parent, bool (*match)(const char *, const void *), const void *ctx, char *out, size_t cap)
{
    if (!mounted) return false;
    size_t pn = strlen(parent);
    for (int i = 0; i < ndirs; i++)
    {
        const char *d = dirs[i];
        if (strncmp(d, parent, pn) || d[pn] != '/' || strchr(d + pn + 1, '/')) continue;   /* direct children only */
        if (match(d + pn + 1, ctx) && strlen(d + pn + 1) < cap) { memcpy(out, d + pn + 1, strlen(d + pn + 1) + 1); return true; }
    }
    return false;
}
