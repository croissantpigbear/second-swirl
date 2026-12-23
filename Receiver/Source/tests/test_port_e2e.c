/**
 * test_port_e2e.c
 *
 * End-to-end test of the port, compiled against a MapleSyrup tree that tools/apply-port.sh has patched. It uses MapleSyrup's
 * REAL headers and links its real controller.c, config_store.c and (patched) hid_map.c; only the Pico SDK, Bluepad32's
 * gamepad header, the SD card and the OLED are faked (tests/sdk, tests/fake_platform.c).
 *
 * Frames are built the way a real console builds them and go in through the PIO model, so this exercises the port's maple.c,
 * the protocol core, vmu.c and the storage module together.
 *
 * "Core 0" is this test calling maple_port_step(); "core 1" is this test calling vmu_storage_service(). One thread plays both
 * so awkward orderings are hit deterministically; test_vmu_store.c covers real concurrency.
 */

#include <controller/uni_controller_type.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "maple.h"                  /* MapleSyrup's own */
#include "config.h"                 /* MapleSyrup's own: addresses */
#include "vmu.h"                    /* MapleSyrup's own */
#include "controller.h"             /* MapleSyrup's own */
#include "config_store.h"           /* MapleSyrup's own */
#include "bluetooth/hid_map.h"      /* MapleSyrup's own (patched) */
#include "display/oled.h"           /* MapleSyrup's own */
#include "storage/sd_card.h"        /* MapleSyrup's own (patched) */
#include "hardware/pio.h"
#include "vmu_port.h"
#include "display/rx_screen.h"
#include "maple_wire.h"
#include "wave_model.h"
#include "fake_platform.h"

bool maple_port_step(void);

static int g_checks, g_fail, g_base;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
static void section(const char *n) { printf("%s\n", n); g_base = g_fail; }
static void verdict(void) { printf("  -> %s\n", g_fail == g_base ? "ok" : "FAILED"); }

/* ------------------------------------------------------------ console simulation */

static uint8_t g_states[WAVE_MAX_STATES];
static uint32_t g_words[WAVE_MAX_STATES / 4];

typedef struct { bool replied; int valid; mw_frame_t f; int sd_io; } reply_t;

static int sd_io(void) { return fp_sd_loads + fp_sd_saves; }

static reply_t xfer(uint8_t cmd, uint8_t dst, const uint8_t *img, unsigned words)
{
    uint8_t w[MW_MAX_FRAME_BYTES];
    mw_frame_t f;
    f.command = cmd; f.dst = dst; f.src = 0x00; f.words = (uint8_t)words;
    if (words) memcpy(f.payload, img, words * 4);
    size_t n = mw_encode(&f, w, sizeof(w));
    size_t ns = wave_tx_states(w, n, g_states, sizeof(g_states));
    size_t nw = wave_rx_words(g_states, ns, g_words, sizeof(g_words) / sizeof(g_words[0]));
    fp_set_rx_words(g_words, nw);

    fp_tx_n = 0;
    int io0 = sd_io();
    reply_t r;
    memset(&r, 0, sizeof(r));
    r.replied = maple_port_step();
    r.sd_io = sd_io() - io0;
    r.valid = r.replied && fp_tx_n && mw_decode(fp_tx, fp_tx_n, &r.f) == MW_OK;
    return r;
}

static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static reply_t write_phase(unsigned ph, unsigned block, const uint8_t *d128)
{
    uint8_t img[8 + 128];
    be32(img, MAPLE_FUNC_STORAGE);
    be32(img + 4, ((uint32_t)ph << 16) | block);
    memcpy(img + 8, d128, 128);
    return xfer(MAPLE_CMD_BLOCK_WRITE, 0x01, img, 34);
}
static reply_t write_block(unsigned block, uint8_t fill)
{
    uint8_t d[128]; memset(d, fill, sizeof(d));
    reply_t r = {0};
    for (unsigned ph = 0; ph < 4; ph++) { r = write_phase(ph, block, d); if (!r.valid || r.f.command != 7) break; }
    return r;
}
static reply_t read_block(unsigned block)
{
    uint8_t img[8]; be32(img, MAPLE_FUNC_STORAGE); be32(img + 4, block);
    return xfer(MAPLE_CMD_BLOCK_READ, 0x01, img, 2);
}

/* core 1 */
static void service(int times, uint32_t ms_each)
{
    for (int i = 0; i < times; i++) { fp_now_us += (uint64_t)ms_each * 1000u; vmu_storage_service(); }
}
/* let a requested switch complete: service loads, a frame adopts it between frames, service saves the old bank */
static void settle_switch(void) { service(1, 20); xfer(MAPLE_CMD_DEVICE_INFO, 0x20, NULL, 0); service(2, 20); }

static uint8_t block_plus_one(int b) { return (uint8_t)(b + 1); }
static uint8_t fill_3c(int b) { (void)b; return 0x3C; }

/* boot exactly as MapleSyrup's main.c does: config, controller, maple_init (vmu_init inside), oled, sd, attach; then run */
static void boot(void)
{
    fp_reset();
    fp_clear_files();
    fp_put_file("vmu_a.bin", block_plus_one);           /* an existing bank-0 save: block b holds b+1 */
    config_store_load();
    controller_state_init();
    maple_init();
    oled_init();
    vmu_sd_attach(sd_init());
    vmu_port_set_maple_running(true);                   /* maple_run() does this */
    rx_screen_invalidate();                             /* a fresh panel each test */
    memset(fp_panel, 0xAA, sizeof(fp_panel));
}

/* the panel should show exactly this (strip state as given, blink phase from the clock of the last service call) */
static bool panel_is(const uint8_t *img, rx_pad_t pad, rx_sd_t sd, uint8_t bank)
{
    rx_screen_view_t v;
    memset(&v, 0, sizeof(v));
    v.vmu = img; v.pad = pad; v.sd = sd; v.bank = bank;
    v.banks_known = rx_screen_last_view()->banks_known; v.banks_used = rx_screen_last_view()->banks_used;   /* checked on their own */
    v.blink_on = ((to_ms_since_boot(get_absolute_time()) / RX_SCREEN_BLINK_MS) & 1u) == 0;
    uint8_t want[1024];
    rx_screen_render(&v, want);
    if (memcmp(want, fp_panel, sizeof(want)) == 0)
        return true;
    int x0 = 128, y0 = 64, x1 = -1, y1 = -1, n = 0;           /* say where it differs */
    for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++)
        if (((want[(y / 8) * 128 + x] ^ fp_panel[(y / 8) * 128 + x]) >> (y % 8)) & 1)
        { n++; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    printf("  panel differs: %d px in x %d..%d, y %d..%d\n", n, x0, x1, y0, y1);
    return false;
}

/* ------------------------------------------------------------ tests */

static void test_pio_layout(void)
{
    section("PIO layout: RX and TX in different blocks, claimed, RX restricted to the two Maple pins");
    boot();
    CHECK_EQ(pio0->instr_used, 24);                     /* RX in MAPLE_PIO (pio0) */
    CHECK_EQ(pio1->instr_used, 30);                     /* TX in pio1 */
    CHECK(pio0->instr_used <= 32 && pio1->instr_used <= 32);
    CHECK(pio0->claimed & (1u << MAPLE_SM_RX));
    CHECK(pio1->claimed & 1u);
    CHECK_EQ(pio0->sm[MAPLE_SM_RX].shiftctrl & 0x1F, 2);
    CHECK_EQ(pio2->instr_used, 0);                      /* left free for the CYW43 driver */
    reply_t r = xfer(MAPLE_CMD_DEVICE_INFO, 0x20, NULL, 0);
    CHECK(r.valid);
    CHECK_EQ(fp_tx_on_rx_block, 0);                     /* replies went out through the TX block */
    verdict();
}

static void test_protocol(void)
{
    section("console frames through the port, with MapleSyrup's real headers");
    boot();
    static const uint8_t spec_id[16] = { 0x00, 0x00, 0x00, 0x0E, 0x7E, 0x7E, 0x3F, 0x40, 0x00, 0x05, 0x10, 0x00, 0x00, 0x0F, 0x41, 0x00 };

    /* maple_init() lets the Bluetooth core pause this one for flash writes (else pairing keys are never saved) */
    CHECK(fp_flash_core_inits >= 1);

    reply_t r = xfer(MAPLE_CMD_DEVICE_INFO, 0x20, NULL, 0);
    CHECK(r.valid && r.f.command == MAPLE_RESP_DEVICE_INFO && r.f.src == (MAPLE_ADDR_CONTROLLER | 0x02) && r.f.dst == MAPLE_ADDR_HOST);   /* + the pack */
    r = xfer(MAPLE_CMD_DEVICE_INFO, MAPLE_ADDR_VMU, NULL, 0);
    CHECK(r.valid && r.f.command == MAPLE_RESP_DEVICE_INFO && r.f.src == MAPLE_ADDR_VMU);
    CHECK(r.valid && memcmp(r.f.payload, spec_id, 16) == 0);

    uint8_t mi[8] = { 0, 0, 0, 2, 0, 0, 0, 0 };
    r = xfer(MAPLE_CMD_GET_MEDIA_INFO, MAPLE_ADDR_VMU, mi, 2);
    CHECK(r.valid && r.f.words == 7);
    CHECK(r.valid && (r.f.payload[8] | (r.f.payload[9] << 8)) == 255);
    CHECK(r.valid && (r.f.payload[20] | (r.f.payload[21] << 8)) == 200);
    CHECK(r.valid && (r.f.payload[22] | (r.f.payload[23] << 8)) == 31);  /* as a real VMU */

    /* the console's file system: bank 0 has a save file, but what does a bank with no file look like? (bank 0 here is
     * MapleSyrup's vmu_a.bin, filled by the test; the formatted case is checked after a switch below) */
    vmu_set_bank(6);                                    /* no vmu_g.bin on the card */
    settle_switch();
    r = read_block(255);                                /* root block, over the bus */
    CHECK(r.valid && r.f.words == 130);
    int magic = 0; for (int i = 0; i < 16; i++) magic += r.valid && r.f.payload[8 + i] == 0x55;
    CHECK_EQ(magic, 16);
    CHECK(r.valid && (r.f.payload[8 + 0x50] | (r.f.payload[8 + 0x51] << 8)) == 200);
    r = read_block(254);                                /* FAT: block 0 free, root end-of-chain */
    CHECK(r.valid && (r.f.payload[8] | (r.f.payload[9] << 8)) == 0xFFFC);
    CHECK(r.valid && (r.f.payload[8 + 510] | (r.f.payload[8 + 511] << 8)) == 0xFFFA);
    CHECK_EQ(fp_sd_creates, 0);                         /* formatted in RAM; nothing written to the card for it */
    CHECK(fp_find_file("vmu_g.bin") == NULL);
    vmu_set_bank(0);
    settle_switch();

    r = read_block(7);                                  /* block 7 holds 8, loaded from vmu_a.bin at boot */
    CHECK(r.valid && r.f.words == 130 && r.f.payload[8] == 8 && r.f.payload[8 + 511] == 8);

    /* the controller state written through MapleSyrup's real controller.c reaches the console byte for byte */
    dc_controller_state_t st = DC_STATE_NEUTRAL;
    st.buttons &= (uint16_t)~(DC_BTN_A | DC_BTN_DPAD_LEFT);
    st.right_trigger = 0x40; st.left_trigger = 0x20; st.joy_x = 0x90; st.joy_y = 0x70; st.joy2_x = 0x81; st.joy2_y = 0x7F;
    controller_state_update(&st);
    uint8_t fc[4] = { 0, 0, 0, 1 };
    r = xfer(MAPLE_CMD_GET_CONDITION, 0x20, fc, 1);
    CHECK(r.valid && r.f.command == MAPLE_RESP_DATA && r.f.words == 3);
    uint16_t btn = (uint16_t)(r.f.payload[4] | (r.f.payload[5] << 8));
    CHECK_EQ(btn, (uint16_t)(st.buttons | 0xF000u));
    CHECK(r.valid && r.f.payload[6] == 0x40 && r.f.payload[7] == 0x20 && r.f.payload[8] == 0x90 && r.f.payload[11] == 0x7F);

    /* what Windows CE games ask the VMU for beyond the usual: the LCD's media info, the clock, the LCD read back */
    uint8_t lcdmi[8] = { 0, 0, 0, 4, 0, 0, 0, 0 };
    r = xfer(MAPLE_CMD_GET_MEDIA_INFO, MAPLE_ADDR_VMU, lcdmi, 2);
    CHECK(r.valid && r.f.command == MAPLE_RESP_DATA && r.f.words == 2 && r.f.payload[4] == 47 && r.f.payload[5] == 31);
    uint8_t clk[8] = { 0, 0, 0, 8, 0, 0, 0, 0 };
    r = xfer(MAPLE_CMD_BLOCK_READ, MAPLE_ADDR_VMU, clk, 2);
    CHECK(r.valid && r.f.command == MAPLE_RESP_DATA && r.f.words == 3);
    r = xfer(MAPLE_CMD_BLOCK_READ, MAPLE_ADDR_VMU, lcdmi, 2);
    CHECK(r.valid && r.f.command == MAPLE_RESP_DATA && r.f.words == 50);
    /* the formatted bank's media info carries its root block's own layout */
    r = xfer(MAPLE_CMD_GET_MEDIA_INFO, MAPLE_ADDR_VMU, mi, 2);
    CHECK(r.valid && r.f.words == 7);

    /* the Puru Puru Pack in slot 2: a game sets it vibrating, and bt.c's service loop gets strength and duration */
    {
        uint8_t st0; uint16_t ms0;
        uint32_t seq0 = maple_port_rumble(&st0, &ms0);
        uint8_t vib[8] = { 0, 0, 1, 0,  0x01, 0x07, 0x10, 0x00 };     /* function 0x100; continuous, full power */
        r = xfer(14, 0x02, vib, 2);
        CHECK(r.valid && r.f.command == 7);
        uint8_t st; uint16_t ms;
        CHECK(maple_port_rumble(&st, &ms) != seq0);
        CHECK(st == 255 && ms == 5000);
        uint8_t stop[8] = { 0, 0, 1, 0,  0, 0, 0, 0 };
        xfer(14, 0x02, stop, 2);
        maple_port_rumble(&st, &ms);
        CHECK(st == 0 && ms == 0);
        r = xfer(1, 0x02, NULL, 0);
        CHECK(r.valid && r.f.command == 5 && r.f.payload[2] == 1);   /* function 0x100 */
    }

    /* Windows CE enumerates with ALLINFO, the controller too; GET_LAST_ERROR always answers OK */
    r = xfer(2, 0x20, NULL, 0);
    CHECK(r.valid && r.f.command == 6 && r.f.words == 48 && r.f.src == 0x23);   /* VMU in slot 1, Puru Puru Pack in 2 */
    r = xfer(2, MAPLE_ADDR_VMU, NULL, 0);
    CHECK(r.valid && r.f.command == 6 && r.f.words == 48);
    r = xfer(13, MAPLE_ADDR_VMU, NULL, 0);
    CHECK(r.valid && r.f.command == 7);

    CHECK_EQ(xfer(0x55, MAPLE_ADDR_VMU, NULL, 0).f.command, 0xFD);   /* unknown command */
    maple_port_log_activity(5000);                      /* prints "[maple] 2s: pad info:.. | vmu .. | rx ok:.." */
    maple_port_log_misses();
    /* the log goes to the card only when it has a maple_log.on file */
    service(2, 20);
    CHECK_EQ(fp_log_restarts, 0);
    CHECK_EQ(fp_log_len, 0);
    /* with the file there (checked once per power-on), the same lines reach maple_log.txt: the frames, what we answered,
     * and the unanswered command */
    boot();
    fp_put_file("maple_log.on", fill_3c);
    fp_put_file("maple_pad.on", fill_3c);                /* and the [pad] lines (what the console is sent) */
    {
        dc_controller_state_t ps = DC_STATE_NEUTRAL;
        ps.joy_y = 0x10;
        controller_state_update(&ps);
        uint8_t f1[4] = { 0, 0, 0, 1 };
        service(1, 20);                                  /* the card is looked at: logging on, [pad] on */
        xfer(MAPLE_CMD_GET_CONDITION, 0x20, f1, 1);
    }
    r = xfer(2, 0x20, NULL, 0);
    r = xfer(13, MAPLE_ADDR_VMU, NULL, 0);
    CHECK_EQ(xfer(0x55, MAPLE_ADDR_VMU, NULL, 0).f.command, 0xFD);
    service(2, 20);
    CHECK(fp_log_restarts >= 1 && strstr(fp_log_text, "Maple log since power-on") != NULL);
    CHECK(strstr(fp_log_text, "[maple] frame to 20: all(2) 0 words") != NULL);
    CHECK(strstr(fp_log_text, "[maple] frame to 01: lasterr(13)") != NULL && strstr(fp_log_text, "-> 7") != NULL);
    CHECK(strstr(fp_log_text, "not answered: VMU command 85") != NULL);
    CHECK(strstr(fp_log_text, "[pad]") != NULL && strstr(fp_log_text, "stick 128,16") != NULL);                            /* prints "[maple] not answered: VMU command 85 ..." */
    CHECK_EQ(xfer(MAPLE_CMD_DEVICE_INFO, 0x04, NULL, 0).replied, 0); /* an empty slot: silent */
    verdict();
}

static void test_storage_off_the_maple_core(void)
{
    section("the Maple core never touches the card; one debounced save happens on core 1");
    boot();
    int io0 = sd_io(), io_frames = 0;
    for (unsigned b = 100; b < 140; b++)
    {
        reply_t r = write_block(b, (uint8_t)(0x90 + b % 16));
        CHECK(r.valid && r.f.command == 7);
        io_frames += r.sd_io;
    }
    CHECK_EQ(io_frames, 0);
    CHECK_EQ(sd_io(), io0);
    service(1, 500);  CHECK_EQ(fp_sd_saves, 0);
    service(1, 2000); CHECK_EQ(fp_sd_saves, 1);
    fp_file_t *f = fp_find_file("vmu_a.bin");
    CHECK(f && f->data[100 * 512] == 0x90 + 100 % 16 && f->data[10 * 512] == 11);
    verdict();
}

static void test_lcd(void)
{
    section("VMU screen: drawn at 2x on the OLED from core 1, never from the Maple core; quiet when nothing changes");
    boot();
    service(40, 20);                                    /* first full draw, and any start-up activity arrow runs out */
    CHECK(panel_is(NULL, RX_PAD_NONE, RX_SD_OK, 0));
    uint8_t lcd[8 + 192]; memset(lcd, 0, sizeof(lcd)); be32(lcd, MAPLE_FUNC_LCD);
    for (int i = 0; i < 192; i++) lcd[8 + i] = (uint8_t)(i * 5 + 3);
    int calls = fp_oled_calls;
    reply_t r = xfer(MAPLE_CMD_BLOCK_WRITE, MAPLE_ADDR_VMU, lcd, 50);
    CHECK(r.valid && r.f.command == 7);
    CHECK_EQ(fp_oled_calls, calls);                     /* the Maple core sends nothing to the screen */
    service(2, 20);                                     /* 8 pages, 4 per call */
    CHECK(panel_is(lcd + 8, RX_PAD_NONE, RX_SD_OK, 0));
    int bad = 0;                                        /* and independently of the renderer: 2x, turned 180 degrees */
    for (int y = 0; y < 64; y++) for (int x = 0; x < 96; x++)
    {
        int sx = 47 - x / 2, sy = 31 - y / 2;
        bad += ((fp_panel[(y / 8) * 128 + x] >> (y % 8)) & 1) != ((lcd[8 + sy * 6 + sx / 8] >> (7 - sx % 8)) & 1);
    }
    CHECK_EQ(bad, 0);
    calls = fp_oled_calls;
    service(10, 20);
    CHECK_EQ(fp_oled_calls, calls);                     /* nothing changed, nothing sent */
    lcd[8 + 100] ^= 0x01;                               /* one pixel */
    xfer(MAPLE_CMD_BLOCK_WRITE, MAPLE_ADDR_VMU, lcd, 50);
    long b0 = fp_oled_span_bytes;
    service(1, 20);
    CHECK_EQ(fp_oled_span_bytes - b0, 2);               /* two columns of one page */
    CHECK(panel_is(lcd + 8, RX_PAD_NONE, RX_SD_OK, 0));
    verdict();
}

static void test_status_screen(void)
{
    section("status strip through the port: controller, SD card and bank, as bt.c, hid_map.c and the storage set them");
    boot();
    static int pad;                                     /* stands in for Bluepad32's uni_hid_device_t */
    rx_screen_pad_connected(&pad);                      /* what the patched bt.c calls */
    service(40, 20);
    CHECK(panel_is(NULL, RX_PAD_LINKING, RX_SD_OK, 0));
    rx_screen_pad_ready(&pad);
    service(2, 20);
    CHECK(panel_is(NULL, RX_PAD_READY, RX_SD_OK, 0));

    /* SELECT+RB: the new bank number appears */
    uni_gamepad_t held, released;
    memset(&held, 0, sizeof(held)); memset(&released, 0, sizeof(released));
    held.buttons = BUTTON_SHOULDER_R; held.misc_buttons = MISC_BUTTON_SELECT;
    dc_controller_state_t out;
    hid_map_gamepad(&held, &out);
    hid_map_gamepad(&released, &out);
    service(1, 20);                                     /* the new bank is loaded; the Maple core has not swapped yet */
    CHECK(vmu_port_status().switching);
    settle_switch();
    service(40, 20);
    CHECK_EQ(vmu_get_bank(), 1);
    CHECK(panel_is(NULL, RX_PAD_READY, RX_SD_OK, 1));

    /* the console saves: unsaved dot, then the write arrow, then the tick */
    write_block(50, 0x77);
    service(2, 20);
    CHECK(panel_is(NULL, RX_PAD_READY, RX_SD_UNSAVED, 1));
    int saves = fp_sd_saves;
    service(1, 2500);
    CHECK_EQ(fp_sd_saves, saves + 1);
    service(1, 20);
    CHECK(panel_is(NULL, RX_PAD_READY, RX_SD_WRITING, 1));
    service(40, 20);
    CHECK(panel_is(NULL, RX_PAD_READY, RX_SD_OK, 1));

    /* no card, controller gone */
    vmu_sd_attach(false);
    rx_screen_pad_disconnected(&pad);
    service(2, 20);
    CHECK(panel_is(NULL, RX_PAD_NONE, RX_SD_NONE, 1));
    verdict();
}

static uint32_t wire_hash(const uint8_t *img, unsigned words)
{
    uint8_t wire[64];
    for (unsigned i = 0; i < words * 4; i += 4) for (int j = 0; j < 4; j++) wire[i + j] = img[i + 3 - j];
    return vmu_store_hash(wire, words * 4);
}

static void test_game_id(void)
{
    section("GameID (command 0x21 from maple.h): ACKed at once, own blank banks, no blank files written, config bank");
    boot();
    const uint8_t id1[12] = { 'T', 'E', 'S', 'T', 'G', 'A', 'M', 'E', '0', '0', '0', '1' };
    uint32_t h1 = wire_hash(id1, 3);
    CHECK_EQ(MAPLE_CMD_GAME_ID, 0x21);

    reply_t r = xfer(MAPLE_CMD_GAME_ID, MAPLE_ADDR_VMU, id1, 3);
    CHECK(r.valid && r.f.command == 7);
    CHECK_EQ(r.sd_io, 0);
    CHECK_EQ(g_current_game_hash, 0u);
    settle_switch();
    CHECK_EQ(g_current_game_hash, h1);                  /* MapleSyrup's per-game button config now sees the game */
    CHECK(vmu_port_status().game_hash == h1);
    CHECK_EQ(fp_sd_creates, 0);                         /* a missing bank is NOT written out as 128 KB of blank */
    CHECK_EQ(read_block(7).f.payload[8], 0xFF);         /* its bank 0 starts blank */
    write_block(7, 0x42);
    service(1, 2500);
    char name[32];
    vmu_store_filename(h1, 0, name, sizeof(name));
    fp_file_t *f = fp_find_file(name);
    CHECK(f && f->data[7 * 512] == 0x42);
    CHECK_EQ(fp_find_file("vmu_a.bin")->data[7 * 512], 8);   /* the shared bank 0 was not touched */

    /* this game's old shared bucket happens to be bank 0 (vmu_a.bin, which has saves): nothing is copied from it */
    CHECK_EQ(h1 % 10, 0u);
    /* a second game whose old bucket holds a save also starts blank */
    const uint8_t id2[12] = { 'O', 'L', 'D', 'S', 'A', 'V', 'E', 'G', 'A', 'M', 'E', '!' };
    uint32_t h2 = wire_hash(id2, 3);
    char legacy[32];
    vmu_store_filename(0, (uint8_t)(h2 % 10), legacy, sizeof(legacy));
    fp_put_file(legacy, fill_3c);
    xfer(MAPLE_CMD_GAME_ID, MAPLE_ADDR_VMU, id2, 3);
    settle_switch();
    CHECK(vmu_port_status().game_hash == h2);
    CHECK_EQ(read_block(3).f.payload[8], 0xFF);

    /* a bank chosen in MapleSyrup's per-game config (real config_store.c) is where the game starts */
    const uint8_t id3[12] = { 'C', 'O', 'N', 'F', 'I', 'G', 'U', 'R', 'E', 'D', '0', '3' };
    uint32_t h3 = wire_hash(id3, 3);
    game_cfg_t *gc = config_game_alloc(h3);
    CHECK(gc != NULL);
    if (gc) gc->vmu_bank = 4;
    xfer(MAPLE_CMD_GAME_ID, 0x20, id3, 3);              /* the main-peripheral address works too */
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 4);
    CHECK(vmu_port_status().game_hash == h3);
    verdict();
}

/* exactly what openMenu's vm2_set_id() puts in the frame (console memory image): function code, 12-byte ID, optional name */
static reply_t openmenu_set_id(const char *id, const char *name)
{
    uint8_t img[144];
    memset(img, 0, sizeof(img));
    be32(img, MAPLE_FUNC_STORAGE);
    strncpy((char *)img + 4, id, 12);
    if (name) strncpy((char *)img + 16, name, 128);
    return xfer(MAPLE_CMD_GAME_ID, MAPLE_ADDR_VMU, img, name ? 36 : 4);
}

static void test_openmenu_game_id(void)
{
    section("openMenu: ALLINFO says Pico2Maple, so it sends IDs; each game gets its own VMU, keyed on the product ID");
    boot();

    /* 1. openMenu's check_vm2_present(): ALLINFO to the memory card, extended text compared with "Pico2Maple USBBT" */
    reply_t r = xfer(2, MAPLE_ADDR_VMU, NULL, 0);
    CHECK(r.valid && r.f.command == 6 && r.f.words == 48);
    CHECK(r.valid && strncasecmp((const char *)r.f.payload + 112, "Pico2Maple USBBT", 16) == 0);

    /* 2. at boot it sends "openmenu" with no name: the menu gets banks of its own */
    r = openmenu_set_id("openmenu", NULL);
    CHECK(r.valid && r.f.command == 7);                 /* MAPLE_RESPONSE_OK, which vm2_set_id() waits for */
    settle_switch();
    CHECK_EQ(g_current_game_hash, vmu_store_hash((const uint8_t *)"openmenu", 8));

    /* 3. launching game A */
    openmenu_set_id("T-8101N", "Test Game A");
    settle_switch();
    uint32_t ha = vmu_store_hash((const uint8_t *)"T-8101N", 7);
    CHECK_EQ(g_current_game_hash, ha);
    CHECK_EQ(read_block(5).f.payload[8], 0xFF);         /* an empty VMU */
    write_block(5, 0xA1);
    service(1, 2500);
    const char *name_a = "VMU/Test Game A (T-8101N)/bank0.bin";   /* readable: the title and product ID openMenu sent */
    fp_file_t *fa = fp_find_file(name_a);
    CHECK(fa && fa->data[5 * 512] == 0xA1);

    /* 4. game B: a different VMU, game A's save is not there */
    openmenu_set_id("MK-51000", "Test Game B");
    settle_switch();
    uint32_t hb = vmu_store_hash((const uint8_t *)"MK-51000", 8);
    CHECK_EQ(g_current_game_hash, hb);
    CHECK_EQ(read_block(5).f.payload[8], 0xFF);
    write_block(5, 0xB2);
    service(1, 2500);
    const char *name_b = "VMU/Test Game B (MK-51000)/bank0.bin";
    fp_file_t *fb = fp_find_file(name_b);
    CHECK(fb && fb->data[5 * 512] == 0xB2);
    CHECK(fa && fa->data[5 * 512] == 0xA1);             /* game A's file untouched */

    /* the menu never saved, so it has no folder; nothing else was written */
    CHECK(!fp_dir_exists("VMU/openMenu (openmenu)"));
    CHECK(fp_find_file("VMU/openMenu (openmenu)/bank0.bin") == NULL);

    /* 5. back to game A, under another name, then with no name and padded with spaces: still game A's VMU */
    openmenu_set_id("T-8101N", "A different title for the same disc");
    settle_switch();
    CHECK_EQ(g_current_game_hash, ha);
    CHECK_EQ(read_block(5).f.payload[8], 0xA1);
    openmenu_set_id("menu-tmp", NULL); settle_switch();
    openmenu_set_id("T-8101N     ", NULL);
    settle_switch();
    CHECK_EQ(g_current_game_hash, ha);
    CHECK_EQ(read_block(5).f.payload[8], 0xA1);
    write_block(6, 0xA6);
    service(1, 2500);
    CHECK(fa && fa->data[6 * 512] == 0xA6);             /* still saving into the first folder, not "VMU/T-8101N" */
    CHECK(!fp_dir_exists("VMU/A different title for the same disc (T-8101N)") && !fp_dir_exists("VMU/T-8101N"));

    /* 6. the Sonic Adventure stick fix: on for Sonic Adventure 1 and 2 (any region, any case), off again for anything else */
    CHECK_EQ(g_game_stick_fix, 0);
    openmenu_set_id("MK-51117", "SONIC ADVENTURE 2");
    settle_switch();
    CHECK_EQ(g_game_stick_fix, GAME_STICK_FIX_SONIC_DZ);
    openmenu_set_id("T-8101N", "Test Game A");
    settle_switch();
    CHECK_EQ(g_game_stick_fix, 0);
    openmenu_set_id("HDR-0001", "Sonic Adventure");
    settle_switch();
    CHECK_EQ(g_game_stick_fix, GAME_STICK_FIX_SONIC_DZ);
    openmenu_set_id("MK-51000", NULL);                   /* no title: cannot tell, so off */
    settle_switch();
    CHECK_EQ(g_game_stick_fix, 0);
    CHECK(!game_stick_fix_title("Sonic Shuffle") && game_stick_fix_title("Sonic Adventure International"));
    verdict();
}

static uint8_t fill_c7(int b) { (void)b; return 0xC7; }
static uint8_t fill_d4(int b) { (void)b; return 0xD4; }

static void test_readable_names(void)
{
    section("readable folders: titles made safe, earlier hash-named saves moved in, a renamed folder still found");
    boot();
    xfer(2, MAPLE_ADDR_VMU, NULL, 0);

    /* a save made by the previous firmware ("<hash>.V0" in the root) is moved into the game's folder on its first visit */
    uint32_t hc = vmu_store_hash((const uint8_t *)"T-1234", 6);
    char old0[32], old3[32];
    vmu_store_filename(hc, 0, old0, sizeof(old0));
    vmu_store_filename(hc, 3, old3, sizeof(old3));
    fp_put_file(old0, fill_c7);
    fp_put_file(old3, fill_d4);
    openmenu_set_id("T-1234", "Resident Evil Code: Veronica");
    settle_switch();
    const char *dir = "VMU/Resident Evil Code - Veronica (T-1234)";
    CHECK(fp_dir_exists(dir));
    CHECK(fp_find_file(old0) == NULL && fp_find_file(old3) == NULL);
    CHECK(fp_find_file("VMU/Resident Evil Code - Veronica (T-1234)/bank0.bin") != NULL);
    CHECK(fp_find_file("VMU/Resident Evil Code - Veronica (T-1234)/bank3.bin") != NULL);
    CHECK_EQ(read_block(9).f.payload[8], 0xC7);         /* the old bank 0 is what the console sees */
    vmu_set_bank(3); settle_switch();
    CHECK_EQ(read_block(9).f.payload[8], 0xD4);

    /* a folder renamed by hand on a computer is found by its product ID */
    fp_put_file("VMU/My Taxi saves (MK-51035)/bank0.bin", fill_c7);
    openmenu_set_id("MK-51035", "Crazy Taxi");
    settle_switch();
    CHECK_EQ(read_block(9).f.payload[8], 0xC7);
    write_block(9, 0x99);
    service(1, 2500);
    CHECK(fp_find_file("VMU/My Taxi saves (MK-51035)/bank0.bin")->data[9 * 512] == 0x99);
    CHECK(!fp_dir_exists("VMU/Crazy Taxi (MK-51035)"));

    /* a game with no title: "VMU/<ID>", made only when it saves */
    openmenu_set_id("HDR-0001", NULL);
    settle_switch();
    CHECK(!fp_dir_exists("VMU/HDR-0001"));
    write_block(1, 0x11);
    service(1, 2500);
    CHECK(fp_find_file("VMU/HDR-0001/bank0.bin") != NULL);
    CHECK_EQ(fp_sd_creates, 0);
    verdict();
}

static void test_midwrite_swap(void)
{
    section("bank switch never lands mid-write; nothing written before it is lost");
    boot();
    write_block(20, 0xA0);
    vmu_set_bank(3);
    service(1, 20);
    uint8_t d[128];
    memset(d, 0xB1, sizeof(d)); write_phase(0, 30, d);
    xfer(MAPLE_CMD_DEVICE_INFO, 0x20, NULL, 0);
    CHECK_EQ(vmu_get_bank(), 0);
    memset(d, 0xB2, sizeof(d)); write_phase(1, 30, d);
    memset(d, 0xB3, sizeof(d)); write_phase(2, 30, d);
    memset(d, 0xB4, sizeof(d)); write_phase(3, 30, d);
    CHECK_EQ(vmu_get_bank(), 3);
    CHECK_EQ(read_block(30).f.payload[8], 0xFF);
    service(2, 20);
    fp_file_t *f = fp_find_file("vmu_a.bin");
    CHECK(f && f->data[20 * 512] == 0xA0 && f->data[30 * 512] == 0xB1 && f->data[30 * 512 + 384] == 0xB4);
    verdict();
}

static void test_hid_map_bank_combo(void)
{
    section("SELECT+RB / SELECT+LB (patched hid_map.c): one bank step per press either way, no card access; racing on SELECT+LT");
    boot();
    uni_gamepad_t held, released;
    memset(&held, 0, sizeof(held)); memset(&released, 0, sizeof(released));
    held.buttons = BUTTON_SHOULDER_R; held.misc_buttons = MISC_BUTTON_SELECT;
    dc_controller_state_t out;

    int io0 = sd_io();
    for (int i = 0; i < 50; i++) hid_map_gamepad(&held, &out);      /* ~0.5 s of reports with the combo held */
    CHECK_EQ(sd_io(), io0);                                         /* runs in Bluetooth context: never touches the card */
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 1);
    for (int i = 0; i < 50; i++) hid_map_gamepad(&held, &out);      /* still held */
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 1);
    hid_map_gamepad(&released, &out);
    for (int i = 0; i < 5; i++) hid_map_gamepad(&held, &out);       /* a second press */
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 2);

    /* releasing only SELECT, then pressing it again with RB still down, is a new press */
    uni_gamepad_t rb_only = released; rb_only.buttons = BUTTON_SHOULDER_R;
    hid_map_gamepad(&rb_only, &out);
    hid_map_gamepad(&held, &out);
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 3);

    /* SELECT+LB: the previous bank, once per press as well */
    uni_gamepad_t lb_held = released; lb_held.buttons = BUTTON_SHOULDER_L; lb_held.misc_buttons = MISC_BUTTON_SELECT;
    for (int i = 0; i < 50; i++) hid_map_gamepad(&lb_held, &out);
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 2);
    hid_map_gamepad(&released, &out);
    for (int k = 0; k < 3; k++) {                                   /* three quick presses, before any switch is done */
        hid_map_gamepad(&lb_held, &out); hid_map_gamepad(&released, &out);
    }
    settle_switch();
    CHECK_EQ(vmu_get_bank(), 9);                                    /* 2 -> 1 -> 0 -> 9 */
    CHECK(controller_get_mode() != CTRL_MODE_RACING);               /* SELECT+LB no longer picks racing */

    /* racing moved to SELECT+LT (L2) */
    uni_gamepad_t lt_held = released; lt_held.buttons = BUTTON_TRIGGER_L; lt_held.misc_buttons = MISC_BUTTON_SELECT;
    hid_map_gamepad(&lt_held, &out);
    CHECK(controller_get_mode() == CTRL_MODE_RACING);
    controller_set_mode(CTRL_MODE_STANDARD);
    verdict();
}

/* a mode fixed for one game on the settings page: it applies to that game, and the default comes back with the next one */
static void test_game_modes(void)
{
    section("a game's own mode ends with that game; other games start in the settings page's default mode");
    boot();
    const uint8_t id1[12] = { 'R', 'A', 'C', 'E', 'G', 'A', 'M', 'E', '0', '0', '0', '1' }, id2[12] = { 'O', 'T', 'H', 'E', 'R', 'O', 'N', 'E', '0', '0', '0', '2' };
    config_global()->default_ctrl_mode = CTRL_MODE_DUAL_ANALOG;
    controller_set_mode((ctrl_mode_t)config_global()->default_ctrl_mode);       /* as main.c */
    game_cfg_t *gc = config_game_alloc(wire_hash(id1, 3));
    CHECK(gc != NULL);
    if (gc) gc->ctrl_mode = CTRL_MODE_RACING;
    uni_gamepad_t gp; memset(&gp, 0, sizeof(gp));
    dc_controller_state_t out;
    hid_map_gamepad(&gp, &out);
    CHECK(controller_get_mode() == CTRL_MODE_DUAL_ANALOG);
    xfer(MAPLE_CMD_GAME_ID, MAPLE_ADDR_VMU, id1, 3); settle_switch();
    hid_map_gamepad(&gp, &out);
    CHECK(controller_get_mode() == CTRL_MODE_RACING);
    xfer(MAPLE_CMD_GAME_ID, MAPLE_ADDR_VMU, id2, 3); settle_switch();
    hid_map_gamepad(&gp, &out);
    CHECK(controller_get_mode() == CTRL_MODE_DUAL_ANALOG);
    controller_set_mode(CTRL_MODE_TWIN_STICK);                                  /* picked by hand: kept from game to game, as before */
    xfer(MAPLE_CMD_GAME_ID, MAPLE_ADDR_VMU, (const uint8_t *)"THIRDGAME003", 3); settle_switch();
    CHECK(controller_get_mode() == CTRL_MODE_TWIN_STICK);
    controller_set_mode(CTRL_MODE_STANDARD);
    verdict();
}

/* what the console is sent for button A over a second of asking every 16 ms: presses, and the shortest and longest stretch */
static void rapid_second(int *presses, int *shortest, int *longest, bool *first)
{
    dc_controller_state_t st;
    int run = 0; bool was = false; *presses = 0; *shortest = 1000; *longest = 0;
    for (int t = 0; t < 1000; t += 4)
    {
        controller_state_read(&st);
        bool on = !(st.buttons & DC_BTN_A);
        if (t == 0) { *first = on; }
        if (on && !was) (*presses)++;
        if (t && on != was) { if (run < *shortest) *shortest = run; if (run > *longest) *longest = run; run = 0; }
        run += 4; was = on;
        sleep_ms(4);
    }
}

static void test_rapid_fire(void)
{
    section("rapid fire keeps its rate however rarely the pad reports, and starts with the press");
    boot();
    global_cfg_t *g = config_global();
    g->rapid_fire_mask = 1u << DC_SLOT_A; g->rapid_fire_hz = 10;
    uni_gamepad_t gp; memset(&gp, 0, sizeof(gp));
    dc_controller_state_t s;
    int n, lo, hi; bool first;
    for (int round = 0; round < 3; round++)
    {
        gp.buttons = BUTTON_A | BUTTON_B;
        sleep_ms(37);
        hid_map_gamepad(&gp, &s); controller_state_update(&s);                  /* one report, as from an Xbox pad */
        rapid_second(&n, &lo, &hi, &first);
        CHECK(first && n == 10 && lo >= 48 && hi <= 52);
        controller_state_read(&s); CHECK(!(s.buttons & DC_BTN_B));              /* a normal button stays down */
        gp.buttons = 0;
        hid_map_gamepad(&gp, &s); controller_state_update(&s);
        rapid_second(&n, &lo, &hi, &first);
        CHECK_EQ(n, 0);
    }
    /* reports all the time make no difference */
    gp.buttons = BUTTON_A;
    int presses = 0; bool was = false;
    for (int t = 0; t < 1000; t += 4)
    {
        hid_map_gamepad(&gp, &s); controller_state_update(&s); controller_state_read(&s);
        bool on = !(s.buttons & DC_BTN_A);
        presses += on && !was; was = on; sleep_ms(4);
    }
    CHECK_EQ(presses, 10);
    g->rapid_fire_mask = 0;
    controller_set_rapid_fire(0, 0);
    verdict();
}

/* the whole receiver, with a game openMenu named: its folder is found on the card that is put in */
static void test_card_put_in(void)
{
    section("a card put in while a game runs: its folder is found by the game's ID, and the screen's card state follows");
    boot();
    fp_card(false, false); settle_switch();
    CHECK(!vmu_port_status().sd_available);
    vmu_port_note_game((const uint8_t *)"T-8101N", 7, "Some Game", 9); settle_switch();
    fp_put_file("VMU/Older Title (T-8101N)/bank0.bin", fill_3c);
    fp_card(true, true); settle_switch();
    CHECK(vmu_port_status().sd_available);
    CHECK_EQ(vmu_port_live_image()[0], 0x3C);
    verdict();
}

static void test_fix_switch_and_banks(void)
{
    section("the Sonic stick fix: nothing at rest, off and on by hand and by setting; used banks; games noted for the settings page");
    boot(); fp_recent_n = 0;
    uni_gamepad_t gp; memset(&gp, 0, sizeof(gp));
    dc_controller_state_t s;
    fp_put_file("VMU/Sonic Adventure (MK-51000)/bank2.bin", fill_3c);
    fp_find_file("VMU/Sonic Adventure (MK-51000)/bank2.bin")->data[253 * 512] = 0x33;
    fp_put_file("VMU/Sonic Adventure (MK-51000)/bank4.bin", fill_3c);            /* a file, but nothing in its directory */
    vmu_port_note_game((const uint8_t *)"MK-51000", 8, "Sonic Adventure", 15); settle_switch(); service(12, 20);
    hid_map_gamepad(&gp, &s);
    CHECK(s.joy_x == 128 && s.joy_y == 128);                                    /* hands off: the plane flies straight */
    gp.axis_y = -511; hid_map_gamepad(&gp, &s);
    CHECK(s.joy_x == 140 && s.joy_y == 0);
    CHECK(rx_screen_last_view()->banks_known && rx_screen_last_view()->banks_used == 1u << 2);
    CHECK(fp_recent_n == 1 && strcmp(fp_recent[0] + 9, "Sonic Adventure") == 0);

    gp.misc_buttons = MISC_BUTTON_SELECT; gp.dpad = DPAD_DOWN; hid_map_gamepad(&gp, &s);
    CHECK(s.buttons == DC_BUTTONS_RELEASED);
    service(1, 20); CHECK_EQ(rx_screen_last_view()->notice, RX_NOTICE_FIX_OFF);
    gp.misc_buttons = 0; gp.dpad = 0; hid_map_gamepad(&gp, &s);
    CHECK(s.joy_x == 128 && s.joy_y == 0);
    service(150, 20); CHECK_EQ(rx_screen_last_view()->notice, RX_NOTICE_NONE);
    gp.misc_buttons = MISC_BUTTON_SELECT; gp.dpad = DPAD_UP; hid_map_gamepad(&gp, &s);
    gp.misc_buttons = 0; gp.dpad = 0; hid_map_gamepad(&gp, &s);
    CHECK(s.joy_x == 140); service(1, 20); CHECK_EQ(rx_screen_last_view()->notice, RX_NOTICE_FIX_ON);

    /* a save in the live bank shows at once; a bank left keeps its mark */
    vmu_port_live_image()[253 * 512] = 0x33; service(1, 20);
    CHECK_EQ(rx_screen_last_view()->banks_used, 1u << 2 | 1u << 0);
    vmu_set_bank(5); settle_switch(); service(2, 20);
    CHECK_EQ(rx_screen_last_view()->banks_used, 1u << 2 | 1u << 0);

    /* another game, then this one with the fix set to off on the settings page */
    game_cfg_t *gc = config_game_alloc(vmu_store_hash((const uint8_t *)"MK-51000", 8));
    gc->stick_fix = STICK_FIX_OFF;
    vmu_port_note_game((const uint8_t *)"T-1", 3, "Other", 5); settle_switch(); service(12, 20);
    hid_map_gamepad(&gp, &s); CHECK(s.joy_x == 128);
    CHECK(rx_screen_last_view()->banks_known && rx_screen_last_view()->banks_used == 0);
    vmu_port_note_game((const uint8_t *)"MK-51000", 8, "Sonic Adventure", 15); settle_switch();
    hid_map_gamepad(&gp, &s); CHECK(s.joy_x == 128);
    gc->stick_fix = STICK_FIX_ON;
    vmu_port_note_game((const uint8_t *)"T-1", 3, "Other", 5); settle_switch();
    vmu_port_note_game((const uint8_t *)"MK-51000", 8, "Not Its Usual Title", 19); settle_switch();
    hid_map_gamepad(&gp, &s); CHECK(s.joy_x == 140);
    config_game_delete(gc->hash);
    fp_card(false, false); service(1, 20); CHECK(!rx_screen_last_view()->banks_known);
    verdict();
}

static void test_sticks(void)
{
    section("sticks (patched hid_map.c): round dead zone, a larger minimum for Xbox pads, smooth outside it");
    boot();
    uint8_t x, y;
    /* inside the dead zone in any direction: centred (a worn stick resting off-centre) */
    hid_map_stick(60, 50, 15, 95, &x, &y);              /* about 15 % of full throw */
    CHECK(x == 0x80 && y == 0x80);
    hid_map_stick(-70, 0, 15, 95, &x, &y);
    CHECK(x == 0x80 && y == 0x80);
    /* just outside: small, in the right direction */
    hid_map_stick(90, 0, 15, 95, &x, &y);
    CHECK(x > 0x80 && x < 0x80 + 12 && y == 0x80);
    /* full throw at and past outer, both ways */
    hid_map_stick(511, 0, 15, 95, &x, &y);   CHECK(x == 0xFF && y == 0x80);
    hid_map_stick(-512, 0, 15, 95, &x, &y);  CHECK(x == 0x00 && y == 0x80);
    hid_map_stick(0, -490, 15, 95, &x, &y);  CHECK(x == 0x80 && y == 0x00);
    /* a full diagonal keeps its direction (not squared off to a corner, not shrunk) */
    hid_map_stick(362, 362, 15, 95, &x, &y);
    CHECK(x == y && x > 0xD0 && x < 0xEC);
    /* monotonic along an axis */
    uint8_t prev = 0x80; bool mono = true;
    for (int v = 0; v <= 511; v += 7) { hid_map_stick(v, 0, 15, 95, &x, &y); if (x < prev) mono = false; prev = x; }
    CHECK(mono);
    /* a diagonal just outside the circle is not centred (an axis-by-axis dead zone would drop it) */
    hid_map_stick(70, 70, 15, 95, &x, &y);
    CHECK(x > 0x80 && y > 0x80);

    /* through hid_map_gamepad: an Xbox pad resting 18 % off centre reads centred, a PS5 at the same spot does not */
    CHECK_EQ(hid_map_deadzone_for_type(CONTROLLER_TYPE_XBoxOneController), HID_DZ_FLOOR_XBOX);
    CHECK_EQ(hid_map_deadzone_for_type(CONTROLLER_TYPE_PS5Controller), HID_DZ_FLOOR_DEFAULT);
    uni_gamepad_t gp; memset(&gp, 0, sizeof(gp));
    gp.axis_x = 92; gp.axis_y = -10;                    /* about 18 % */
    dc_controller_state_t out;
    hid_map_set_deadzone_floor(hid_map_deadzone_for_type(CONTROLLER_TYPE_XBoxOneController));
    hid_map_gamepad(&gp, &out);
    CHECK(out.joy_x == 0x80 && out.joy_y == 0x80);
    hid_map_set_deadzone_floor(hid_map_deadzone_for_type(CONTROLLER_TYPE_PS5Controller));
    hid_map_gamepad(&gp, &out);
    CHECK(out.joy_x > 0x80);
    /* the web config can raise it further, never lower it below the floor */
    global_cfg_t *g = config_global();
    uint8_t saved = g->deadzone_inner;
    g->deadzone_inner = 30;
    hid_map_gamepad(&gp, &out);
    CHECK(out.joy_x == 0x80);
    g->deadzone_inner = 0;
    gp.axis_x = 60;                                     /* about 12 %: inside the 15 % floor even with the setting at 0 */
    hid_map_gamepad(&gp, &out);
    CHECK(out.joy_x == 0x80);
    g->deadzone_inner = saved;
    hid_map_set_deadzone_floor(HID_DZ_FLOOR_DEFAULT);
    verdict();
}

/* Windows CE games drop the VMU and the rumble pack for good after one lost frame, and look again only when the
 * controller reports them newly inserted. After lost polls (or SELECT + R2) the port reports them unplugged for a few
 * polls, then plugged back in. */
static uint8_t poll_subs(unsigned ms_before)
{
    static const uint8_t cond[4] = { 0, 0, 0, 1 };
    fp_now_us += (uint64_t)ms_before * 1000u;
    reply_t r = xfer(MAPLE_CMD_GET_CONDITION, 0x20, cond, 1);
    return r.valid ? (uint8_t)(r.f.src & 0x03) : 0xFF;
}

static void test_replug(void)
{
    section("lost polls or SELECT + R2: the VMU and the rumble pack are unplugged and plugged back in");
    boot();
    for (int i = 0; i < 40; i++)
        CHECK_EQ(poll_subs(16), 0x03);                  /* steady polling: both always there */

    CHECK_EQ(poll_subs(150), 0x03);                     /* the frame after a 150 ms pause (core paused, polls lost) */
    int hidden = 0;
    for (int i = 0; i < 40; i++)
    {
        uint8_t subs = poll_subs(16);
        if (subs == 0x00) hidden++;
        else CHECK_EQ(subs, 0x03);
        if (i == 2)
        {
            reply_t v = xfer(MAPLE_CMD_DEVICE_INFO, MAPLE_ADDR_VMU, NULL, 0);
            CHECK(!v.replied);                          /* unplugged: no answer, as an empty slot */
        }
    }
    CHECK_EQ(hidden, 20);
    reply_t v = xfer(MAPLE_CMD_DEVICE_INFO, MAPLE_ADDR_VMU, NULL, 0);
    CHECK(v.valid && v.f.command == MAPLE_RESP_DEVICE_INFO);   /* back again */

    CHECK_EQ(poll_subs(150), 0x03);                     /* another pause within 3 s: left alone */
    CHECK_EQ(poll_subs(16), 0x03);

    CHECK_EQ(poll_subs(3000), 0x03);                    /* the console was off: it looks for everything anyway */
    for (int i = 0; i < 40; i++)
        CHECK_EQ(poll_subs(16), 0x03);
    CHECK_EQ(poll_subs(150), 0x03);
    CHECK_EQ(poll_subs(16), 0x00);                      /* a pause after steady play: re-plugged */
    for (int i = 0; i < 30; i++) poll_subs(16);

    for (int i = 0; i < 20; i++)
        CHECK_EQ(poll_subs(16), 0x03);
    poll_subs(3000);
    for (int i = 0; i < 10; i++) poll_subs(16);
    CHECK_EQ(poll_subs(150), 0x03);                     /* a pause before half a second of steady polling: left alone */
    for (int i = 0; i < 10; i++)
        CHECK_EQ(poll_subs(16), 0x03);

    maple_port_replug();                                /* SELECT + R2, from the Bluetooth core */
    CHECK_EQ(poll_subs(16), 0x03);                      /* picked up after this frame */
    hidden = 0;
    for (int i = 0; i < 25; i++)
        hidden += poll_subs(16) == 0x00;
    CHECK_EQ(hidden, 20);

    /* something keeps disturbing the bus: at most 3 automatic re-plugs a minute, then none until the console goes quiet */
    int replugs = 0;
    for (int k = 0; k < 6; k++)
    {
        for (int i = 0; i < 200; i++) poll_subs(16);    /* 3.2 s of play */
        poll_subs(150);
        replugs += poll_subs(16) == 0x00;
    }
    CHECK_EQ(replugs, 3);
    poll_subs(3000);                                    /* console off and on */
    for (int i = 0; i < 40; i++) poll_subs(16);
    poll_subs(150);
    CHECK_EQ(poll_subs(16), 0x00);                      /* allowed again */
    verdict();
}

int main(void)
{
    struct { void (*fn)(void); } tests[] = {
        { test_pio_layout }, { test_protocol }, { test_storage_off_the_maple_core }, { test_lcd }, { test_status_screen },
        { test_game_id }, { test_openmenu_game_id }, { test_readable_names }, { test_midwrite_swap }, { test_hid_map_bank_combo }, { test_game_modes }, { test_rapid_fire }, { test_card_put_in }, { test_fix_switch_and_banks }, { test_sticks }, { test_replug },
    };
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
        tests[i].fn();
    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
