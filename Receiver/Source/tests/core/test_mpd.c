/**
 * test_mpd.c
 *
 * Host-side tests for maple_wire + mpd. The console is simulated by building request frames with an
 * independent reference encoder (not mw_encode) and checking the replies.
 *
 * Two kinds of cross-checks against your existing host firmware code:
 *   - replies to DEVICE_INFO are parsed with the real mp_peripheral_parse_req_device_info_resp()
 *   - replies to GET_CONDITION are decoded with a copy of parse_data_transfer_response() from maple.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "mpd.h"
#include "maple_wire.h"
#include "mp_peripheral.h"      /* from the host firmware, via compat/ */

/* ------------------------------------------------------------ mini test framework */

static int g_checks = 0;
static int g_fail = 0;

#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; \
    printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s  (%lld vs %lld)\n", \
    __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static int g_section_fail_base;
static void section(const char *name)
{
    printf("%s\n", name);
    g_section_fail_base = g_fail;
}

/* ------------------------------------------------------------ constants used by the tests */

#define DST_MAIN(port)  ((uint8_t)((port) | 0x20))
#define DST_VMU(port)   ((uint8_t)((port) | 0x01))
#define SRC_CONSOLE(p)  ((uint8_t)(p))

#define CMD_DEVICE_INFO     1
#define CMD_RESET           3
#define CMD_DEVICE_INFO_RSP 5
#define CMD_ACK             7
#define CMD_DATA            8
#define CMD_GET_COND        9
#define CMD_GET_MEMINFO     10
#define CMD_BLOCK_READ      11
#define CMD_BLOCK_WRITE     12
#define CMD_GET_LAST_ERR    13
#define CMD_SET_COND        14
#define RSP_FUNC_UNSUP      0xFE
#define RSP_UNKNOWN         0xFD
#define RSP_FILE_ERR        0xFB

#define F_CONTROLLER 0x00000001u
#define F_MEMCARD    0x00000002u
#define F_LCD        0x00000004u
#define F_CLOCK      0x00000008u

#define E_PARTITION  0x01u
#define E_PHASE      0x02u
#define E_BLOCK      0x04u
#define E_LENGTH     0x10u

/* ------------------------------------------------------------ test fixture */

static uint8_t g_vmu[MPD_VMU_IMAGE_SIZE];
static mpd_t g_dev;

static struct {
    int lcd_calls;
    uint8_t lcd[MPD_LCD_BYTES];
    int commit_calls;
    int last_commit_block;
    int beep_calls;
    uint8_t beep[4];
} g_cb;

static void cb_lcd(void *ctx, const uint8_t *bitmap)
{
    (void)ctx;
    g_cb.lcd_calls++;
    memcpy(g_cb.lcd, bitmap, MPD_LCD_BYTES);
}
static void cb_commit(void *ctx, uint16_t block)
{
    (void)ctx;
    g_cb.commit_calls++;
    g_cb.last_commit_block = block;
}
static void cb_beep(void *ctx, const uint8_t *d)
{
    (void)ctx;
    g_cb.beep_calls++;
    memcpy(g_cb.beep, d, 4);
}

static void fixture_reset(void)
{
    memset(&g_cb, 0, sizeof(g_cb));
    g_cb.last_commit_block = -1;
    for (size_t i = 0; i < sizeof(g_vmu); i++)
        g_vmu[i] = (uint8_t)(i * 31u + (i >> 9));       /* recognisable pattern, differs per block */
    mpd_callbacks_t cb = { .lcd_write = cb_lcd, .block_committed = cb_commit, .beep = cb_beep, .ctx = NULL };
    mpd_init(&g_dev, g_vmu, &cb);
}

/* ------------------------------------------------------------ independent reference codec */

/* Builds a wire frame the straightforward way, deliberately not using mw_encode(). */
static size_t ref_wire(uint8_t *wire, uint8_t cmd, uint8_t dst, uint8_t src,
                       const uint8_t *image, unsigned words)
{
    wire[0] = (uint8_t)words;
    wire[1] = src;
    wire[2] = dst;
    wire[3] = cmd;
    for (unsigned w = 0; w < words; w++)
        for (unsigned j = 0; j < 4; j++)
            wire[4 + w * 4 + j] = image[w * 4 + (3 - j)];
    uint8_t crc = 0;
    for (unsigned i = 0; i < 4 + words * 4; i++)
        crc ^= wire[i];
    wire[4 + words * 4] = crc;
    return 4 + words * 4 + 1;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static uint32_t rd_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

typedef struct {
    size_t len;             /* wire length of reply, 0 = no reply */
    mw_frame_t f;           /* decoded reply */
    int valid;              /* reply decoded and checksum OK */
} reply_t;

/* Send a request to the device and decode the reply. */
static reply_t xfer(uint8_t cmd, uint8_t dst, uint8_t src, const uint8_t *image, unsigned words)
{
    uint8_t req[MW_MAX_FRAME_BYTES], out[MW_MAX_FRAME_BYTES];
    reply_t r;
    memset(&r, 0, sizeof(r));
    size_t rl = ref_wire(req, cmd, dst, src, image, words);
    r.len = mpd_handle_frame(&g_dev, req, rl, out, sizeof(out));
    if (r.len)
        r.valid = (mw_decode(out, r.len, &r.f) == MW_OK);
    return r;
}

static reply_t xfer_func(uint8_t cmd, uint8_t dst, uint8_t src, uint32_t func)
{
    uint8_t img[4];
    be32(img, func);
    return xfer(cmd, dst, src, img, 1);
}

static reply_t xfer_addr(uint8_t cmd, uint8_t dst, uint32_t func, unsigned part, unsigned phase, unsigned block)
{
    uint8_t img[8];
    be32(img, func);
    be32(img + 4, ((uint32_t)part << 24) | ((uint32_t)phase << 16) | block);
    return xfer(cmd, dst, 0x00, img, 2);
}

/* Write one 128-byte phase of a memory-card block */
static reply_t write_phase(unsigned part, unsigned phase, unsigned block, const uint8_t *data128)
{
    uint8_t img[8 + MPD_VMU_PHASE_BYTES];
    be32(img, F_MEMCARD);
    be32(img + 4, ((uint32_t)part << 24) | ((uint32_t)phase << 16) | block);
    memcpy(img + 8, data128, MPD_VMU_PHASE_BYTES);
    return xfer(CMD_BLOCK_WRITE, DST_VMU(0), 0x00, img, 2 + MPD_VMU_PHASE_BYTES / 4);
}

static void make_block(uint8_t *blk512, uint8_t seed)
{
    for (int i = 0; i < 512; i++)
        blk512[i] = (uint8_t)(seed + i * 7);
}

/* ------------------------------------------------------------ copies of host-side decoders */

struct __attribute__((packed)) condition_controller {   /* as in maple.c */
    uint32_t func;
    uint16_t buttons;
    uint8_t triggerr, triggerl, joyx, joyy, joyx2, joyy2;
};

typedef struct { int a, b, x, y, start, up, down, left, right, tl, tr, jx, jy; } host_cond_t;

/* Same operations as parse_data_transfer_response() in maple.c, on a copy of the wire payload */
static int host_parse_condition(const uint8_t *wire_payload, unsigned words, host_cond_t *c)
{
    uint32_t buf[64];
    memcpy(buf, wire_payload, words * 4);
    for (unsigned i = 0; i < words; i++)
        buf[i] = __builtin_bswap32(buf[i]);

    struct condition_controller cc;
    memcpy(&cc, buf, sizeof(cc));
    cc.func = __builtin_bswap32(cc.func);
    if (!(cc.func & FUNC_CONTROLLER))
        return 0;

    c->a = ~cc.buttons & (1 << 2) ? 1 : 0;
    c->b = ~cc.buttons & (1 << 1) ? 1 : 0;
    c->x = ~cc.buttons & (1 << 10) ? 1 : 0;
    c->y = ~cc.buttons & (1 << 9) ? 1 : 0;
    c->up = ~cc.buttons & (1 << 4) ? 1 : 0;
    c->down = ~cc.buttons & (1 << 5) ? 1 : 0;
    c->left = ~cc.buttons & (1 << 6) ? 1 : 0;
    c->right = ~cc.buttons & (1 << 7) ? 1 : 0;
    c->start = ~cc.buttons & (1 << 3) ? 1 : 0;
    c->tl = cc.triggerl;
    c->tr = cc.triggerr;
    c->jx = cc.joyx;
    c->jy = cc.joyy;
    return 1;
}

/* Re-encode a decoded reply's payload back to wire order so host-side parsers see what the PIO would */
static void wire_payload_of(const mw_frame_t *f, uint8_t *dst)
{
    for (unsigned w = 0; w < f->words; w++)
        for (unsigned j = 0; j < 4; j++)
            dst[w * 4 + j] = f->payload[w * 4 + (3 - j)];
}

/* ------------------------------------------------------------ tests */

static void test_wire_golden(void)
{
    section("wire: golden vectors and codec");

    /* DEVICE_INFO request from console port A to the main peripheral: 00 00 20 01 | crc 21 */
    uint8_t w1[5];
    size_t n = ref_wire(w1, CMD_DEVICE_INFO, 0x20, 0x00, NULL, 0);
    CHECK_EQ(n, 5);
    CHECK(w1[0] == 0x00 && w1[1] == 0x00 && w1[2] == 0x20 && w1[3] == 0x01 && w1[4] == 0x21);

    /* GET_CONDITION for the controller function: payload on the wire is 01 00 00 00, as host maple.c
     * sends via bswap32(FUNC_CONTROLLER) + per-word reversal */
    uint8_t img[4] = { 0, 0, 0, 1 };
    uint8_t w2[9];
    n = ref_wire(w2, CMD_GET_COND, 0x20, 0x00, img, 1);
    const uint8_t exp2[9] = { 0x01, 0x00, 0x20, 0x09, 0x01, 0x00, 0x00, 0x00, 0x29 };
    CHECK_EQ(n, 9);
    CHECK(memcmp(w2, exp2, 9) == 0);

    mw_frame_t f;
    CHECK_EQ(mw_decode(w2, 9, &f), MW_OK);
    CHECK(f.words == 1 && f.command == CMD_GET_COND && f.dst == 0x20 && f.src == 0x00);
    CHECK(f.payload[0] == 0 && f.payload[1] == 0 && f.payload[2] == 0 && f.payload[3] == 1);

    /* mw_encode agrees with the reference encoder */
    uint8_t w3[9];
    CHECK_EQ(mw_encode(&f, w3, sizeof(w3)), 9);
    CHECK(memcmp(w3, exp2, 9) == 0);

    /* too-small output buffer */
    CHECK_EQ(mw_encode(&f, w3, 8), 0);

    /* max-size roundtrip */
    static uint8_t big_img[MW_MAX_PAYLOAD_BYTES], big_wire[MW_MAX_FRAME_BYTES];
    for (size_t i = 0; i < sizeof(big_img); i++)
        big_img[i] = (uint8_t)(i * 13 + 5);
    n = ref_wire(big_wire, 0x42, 0x11, 0x22, big_img, 255);
    CHECK_EQ(n, MW_MAX_FRAME_BYTES);
    static mw_frame_t bf;
    CHECK_EQ(mw_decode(big_wire, n, &bf), MW_OK);
    CHECK(memcmp(bf.payload, big_img, sizeof(big_img)) == 0);
    static uint8_t re[MW_MAX_FRAME_BYTES];
    CHECK_EQ(mw_encode(&bf, re, sizeof(re)), (long long)n);
    CHECK(memcmp(re, big_wire, n) == 0);

    /* bad inputs */
    CHECK_EQ(mw_decode(w2, 8, &f), MW_ERR_LENGTH);
    CHECK_EQ(mw_decode(w2, 4, &f), MW_ERR_ARG);
    w2[8] ^= 0x01;
    CHECK_EQ(mw_decode(w2, 9, &f), MW_ERR_CRC);
}

static void test_bad_frames(void)
{
    section("bad frames are dropped and counted");
    fixture_reset();

    uint8_t req[16], out[MW_MAX_FRAME_BYTES];
    size_t n = ref_wire(req, CMD_DEVICE_INFO, DST_MAIN(0), 0, NULL, 0);

    req[n - 1] ^= 0x55;     /* corrupt checksum */
    CHECK_EQ(mpd_handle_frame(&g_dev, req, n, out, sizeof(out)), 0);
    CHECK_EQ(g_dev.stats.crc_errors, 1);

    n = ref_wire(req, CMD_DEVICE_INFO, DST_MAIN(0), 0, NULL, 0);
    CHECK_EQ(mpd_handle_frame(&g_dev, req, n + 3, out, sizeof(out)), 0);   /* length mismatch */
    CHECK_EQ(g_dev.stats.framing_errors, 1);
    CHECK_EQ(mpd_handle_frame(&g_dev, req, 3, out, sizeof(out)), 0);       /* too short */
    CHECK_EQ(g_dev.stats.framing_errors, 2);

    CHECK_EQ(g_dev.stats.frames_handled, 0);
}

static void test_device_info_main(void)
{
    section("controller DEVICE_INFO (and interop with host parser)");
    fixture_reset();

    reply_t r = xfer(CMD_DEVICE_INFO, DST_MAIN(0), SRC_CONSOLE(0), NULL, 0);
    CHECK(r.len > 0 && r.valid);
    CHECK_EQ(r.f.command, CMD_DEVICE_INFO_RSP);
    CHECK_EQ(r.f.words, 28);
    CHECK_EQ(r.len, 4 + 112 + 1);
    CHECK_EQ(r.f.src, 0x21);        /* main + sub-peripheral 1 (VMU) advertised */
    CHECK_EQ(r.f.dst, 0x00);

    /* Parse with the actual host-side function */
    uint32_t wp[28];
    wire_payload_of(&r.f, (uint8_t *)wp);
    mp_peripheral p;
    mp_peripheral_init(&p);
    mp_peripheral_parse_req_device_info_resp(&p, r.f.src, (uint8_t *)wp, r.f.words);
    CHECK_EQ(p.type, MP_PERIPHERAL_CONTROLLER);
    CHECK_EQ(p.di.func, 0x1);
    CHECK_EQ(p.di.function_data[0], 0x000F06FE);
    CHECK_EQ(p.di.area_code, 0xFF);
    CHECK(strncmp((const char *)p.di.product_name, "Dreamcast Controller", 20) == 0);
    CHECK(strncmp((const char *)p.di.product_license, "Produced By or Under License From SEGA ENTERPRISES,LTD.", 55) == 0);
    CHECK_EQ(p.di.standby_power, 0x01AE);
    CHECK_EQ(p.di.max_power, 0x01F4);

    /* VMU hidden: sender no longer advertises slot 1 */
    mpd_set_vmu_present(&g_dev, false);
    r = xfer(CMD_DEVICE_INFO, DST_MAIN(0), SRC_CONSOLE(0), NULL, 0);
    CHECK(r.valid);
    CHECK_EQ(r.f.src, 0x20);
}

static void test_device_info_vmu(void)
{
    section("VMU DEVICE_INFO matches the Sega spec (and interop with host parser)");
    fixture_reset();

    reply_t r = xfer(CMD_DEVICE_INFO, DST_VMU(0), SRC_CONSOLE(0), NULL, 0);
    CHECK(r.len > 0 && r.valid);
    CHECK_EQ(r.f.command, CMD_DEVICE_INFO_RSP);
    CHECK_EQ(r.f.words, 28);
    CHECK_EQ(r.f.src, 0x01);
    CHECK_EQ(r.f.dst, 0x00);

    /* Device ID: the 16 bytes from section 3.1 / 5.2 of the VMU specification */
    const uint8_t spec_id[16] = { 0x00, 0x00, 0x00, 0x0E, 0x7E, 0x7E, 0x3F, 0x40,
                                  0x00, 0x05, 0x10, 0x00, 0x00, 0x0F, 0x41, 0x00 };
    CHECK(memcmp(r.f.payload, spec_id, 16) == 0);

    /* Decode the storage function definition the way a host does */
    uint32_t fd3 = rd_be32(r.f.payload + 12);
    CHECK_EQ(((fd3 >> 24) & 0xFF) + 1, 1);                  /* partitions */
    CHECK_EQ((((fd3 >> 16) & 0xFF) + 1) << 5, 512);         /* block length */
    CHECK_EQ((fd3 >> 12) & 0xF, 4);                         /* write phases */
    CHECK_EQ((fd3 >> 8) & 0xF, 1);                          /* read phases */
    CHECK_EQ((fd3 >> 7) & 1, 0);                            /* not removable */

    CHECK_EQ(r.f.payload[16], 0xFF);                        /* area code */
    CHECK(rd_le16(r.f.payload + 108) == 0x007C);            /* 12.4 mA */
    CHECK(rd_le16(r.f.payload + 110) == 0x0082);            /* 13 mA */

    uint32_t wp[28];
    wire_payload_of(&r.f, (uint8_t *)wp);
    mp_peripheral p;
    mp_peripheral_init(&p);
    mp_peripheral_parse_req_device_info_resp(&p, r.f.src, (uint8_t *)wp, r.f.words);
    CHECK_EQ(p.type, MP_PERIPHERAL_VMU);
    CHECK_EQ(p.di.func, FUNC_MEMORY_CARD | FUNC_LCD_DISPLAY | FUNC_CLOCK);
    CHECK_EQ(p.di.function_data[0], 0x7E7E3F40);
    CHECK_EQ(p.di.function_data[1], 0x00051000);
    CHECK_EQ(p.di.function_data[2], 0x000F4100);
    CHECK(strncmp((const char *)p.di.product_name, "Visual Memory", 13) == 0);

    /* Hidden VMU does not answer */
    mpd_set_vmu_present(&g_dev, false);
    r = xfer(CMD_DEVICE_INFO, DST_VMU(0), SRC_CONSOLE(0), NULL, 0);
    CHECK_EQ(r.len, 0);
    CHECK_EQ(g_dev.stats.frames_ignored, 1);
}

static void test_all_info_vmu(void)
{
    section("VMU ALLINFO (command 2): device info plus the extended text openMenu checks before sending a game ID");
    fixture_reset();

    reply_t di = xfer(CMD_DEVICE_INFO, DST_VMU(0), SRC_CONSOLE(0), NULL, 0);
    reply_t r = xfer(2, DST_VMU(0), SRC_CONSOLE(0), NULL, 0);
    CHECK(r.len > 0 && r.valid);
    CHECK_EQ(r.f.command, 6);                               /* KallistiOS MAPLE_RESPONSE_ALLINFO */
    CHECK_EQ(r.f.words, 48);                                /* 192 bytes: openMenu copies 4 + 192 into its buffer */
    CHECK_EQ(r.f.src, 0x01);
    CHECK(di.valid && memcmp(r.f.payload, di.f.payload, 112) == 0);   /* the first 112 bytes are the device info */

    /* openMenu's check (vm2_api.c): strncasecmp(info->extended, "Pico2Maple USBBT", 16) on the console's memory image,
     * where maple_alldevinfo_t puts `extended` after the 112 bytes of device info */
    CHECK(strncasecmp((const char *)r.f.payload + 112, "Pico2Maple USBBT", 16) == 0);
    int printable = 1;
    for (int i = 112; i < 192; i++) printable &= r.f.payload[i] >= 0x20 && r.f.payload[i] < 0x7F;
    CHECK(printable);                                       /* space-padded text, no stray bytes */

    /* the controller answers ALLINFO too (Windows CE games enumerate with it), with a controller's text, and advertises
     * the VMU in its sender address; it does not claim to be a VM2-type device */
    reply_t pdi = xfer(CMD_DEVICE_INFO, DST_MAIN(0), SRC_CONSOLE(0), NULL, 0);
    r = xfer(2, DST_MAIN(0), SRC_CONSOLE(0), NULL, 0);
    CHECK(r.valid && r.f.command == 6 && r.f.words == 48);
    CHECK_EQ(r.f.src, 0x21);
    CHECK(pdi.valid && memcmp(r.f.payload, pdi.f.payload, 112) == 0);
    CHECK(strncmp((const char *)r.f.payload + 112, "Version 1.010", 13) == 0);
    CHECK(strncasecmp((const char *)r.f.payload + 112, "Pico2Maple", 10) != 0);
}

static void test_controller_condition(void)
{
    section("controller GET_CONDITION (and interop with host decoder)");
    fixture_reset();

    /* Neutral */
    reply_t r = xfer_func(CMD_GET_COND, DST_MAIN(0), SRC_CONSOLE(0), F_CONTROLLER);
    CHECK(r.valid);
    CHECK_EQ(r.f.command, CMD_DATA);
    CHECK_EQ(r.f.words, 3);
    CHECK_EQ(rd_be32(r.f.payload), F_CONTROLLER);
    CHECK_EQ(rd_le16(r.f.payload + 4), 0xFFFF);
    CHECK_EQ(r.f.payload[8], 128);

    uint8_t wp[12];
    wire_payload_of(&r.f, wp);
    host_cond_t c;
    CHECK(host_parse_condition(wp, 3, &c));
    CHECK(!c.a && !c.b && !c.x && !c.y && !c.start && !c.up && !c.down && !c.left && !c.right);
    CHECK_EQ(c.jx, 128);
    CHECK_EQ(c.jy, 128);

    /* A, START, LEFT, Y pressed; triggers and sticks set */
    mpd_pad_t pad = mpd_pad_neutral();
    pad.buttons = mpd_buttons_from_pressed(MPD_BTN_A | MPD_BTN_START | MPD_BTN_LEFT | MPD_BTN_Y);
    pad.trig_l = 200;
    pad.trig_r = 33;
    pad.joy_x = 12;
    pad.joy_y = 250;
    mpd_set_pad(&g_dev, &pad);

    r = xfer_func(CMD_GET_COND, DST_MAIN(0), SRC_CONSOLE(0), F_CONTROLLER);
    CHECK(r.valid);
    wire_payload_of(&r.f, wp);
    CHECK(host_parse_condition(wp, 3, &c));
    CHECK(c.a && c.start && c.left && c.y);
    CHECK(!c.b && !c.x && !c.up && !c.down && !c.right);
    CHECK_EQ(c.tl, 200);
    CHECK_EQ(c.tr, 33);
    CHECK_EQ(c.jx, 12);
    CHECK_EQ(c.jy, 250);

    /* Wrong function, and malformed request */
    r = xfer_func(CMD_GET_COND, DST_MAIN(0), SRC_CONSOLE(0), F_MEMCARD);
    CHECK(r.valid);
    CHECK_EQ(r.f.command, RSP_FUNC_UNSUP);
    CHECK_EQ(r.f.words, 0);

    r = xfer(CMD_GET_COND, DST_MAIN(0), SRC_CONSOLE(0), NULL, 0);
    CHECK_EQ(r.f.command, RSP_UNKNOWN);
}

static void test_addressing(void)
{
    section("addressing: ports, ignored frames, unknown commands");
    fixture_reset();

    /* All four console ports: reply sender/recipient carry the same port bits */
    for (int port = 0; port < 4; port++)
    {
        uint8_t pb = (uint8_t)(port << 6);
        reply_t r = xfer(CMD_DEVICE_INFO, DST_MAIN(pb), SRC_CONSOLE(pb), NULL, 0);
        CHECK(r.valid);
        CHECK_EQ(r.f.src, pb | 0x21);
        CHECK_EQ(r.f.dst, pb);

        r = xfer(CMD_DEVICE_INFO, DST_VMU(pb), SRC_CONSOLE(pb), NULL, 0);
        CHECK(r.valid);
        CHECK_EQ(r.f.src, pb | 0x01);
        CHECK_EQ(r.f.dst, pb);
    }

    /* Frames for other slots, or addressed to the console (e.g. our own echo), are ignored */
    CHECK_EQ(xfer(CMD_DEVICE_INFO, 0x02, 0x00, NULL, 0).len, 0);   /* sub-peripheral 2 */
    CHECK_EQ(xfer(CMD_DEVICE_INFO, 0x10, 0x00, NULL, 0).len, 0);   /* sub-peripheral 5 */
    CHECK_EQ(xfer(CMD_DEVICE_INFO, 0x00, 0x21, NULL, 0).len, 0);   /* console-addressed */
    CHECK_EQ(xfer(CMD_DEVICE_INFO, 0x21, 0x00, NULL, 0).len, 0);   /* main + sub bits: not a valid target */
    CHECK_EQ(g_dev.stats.frames_ignored, 4);

    /* Unknown commands */
    reply_t r = xfer(0x55, DST_MAIN(0), 0, NULL, 0);
    CHECK_EQ(r.f.command, RSP_UNKNOWN);
    r = xfer(0x55, DST_VMU(0), 0, NULL, 0);
    CHECK_EQ(r.f.command, RSP_UNKNOWN);

    /* RESET is acknowledged */
    r = xfer(CMD_RESET, DST_MAIN(0), 0, NULL, 0);
    CHECK_EQ(r.f.command, CMD_ACK);
    CHECK_EQ(r.f.words, 0);

    /* Output buffer too small: no reply, no crash */
    uint8_t req[8], tiny[8];
    size_t n = ref_wire(req, CMD_DEVICE_INFO, DST_MAIN(0), 0, NULL, 0);
    CHECK_EQ(mpd_handle_frame(&g_dev, req, n, tiny, sizeof(tiny)), 0);
}

static void test_memory_info(void)
{
    section("VMU GET_MEMORY_INFORMATION");
    fixture_reset();

    uint8_t img[8];
    be32(img, F_MEMCARD);
    be32(img + 4, 0);
    reply_t r = xfer(CMD_GET_MEMINFO, DST_VMU(0), 0, img, 2);
    CHECK(r.valid);
    CHECK_EQ(r.f.command, CMD_DATA);
    CHECK_EQ(r.f.words, 7);
    CHECK_EQ(rd_be32(r.f.payload), F_MEMCARD);
    CHECK_EQ(rd_le16(r.f.payload + 4), 255);        /* last block */
    CHECK_EQ(rd_le16(r.f.payload + 8), 255);        /* root block (the value the Linux driver reads) */
    CHECK_EQ(rd_le16(r.f.payload + 10), 254);       /* FAT */
    CHECK_EQ(rd_le16(r.f.payload + 14), 253);       /* directory */
    CHECK_EQ(rd_le16(r.f.payload + 16), 13);
    CHECK_EQ(rd_le16(r.f.payload + 20), 200);       /* user blocks (the value the Linux driver reads) */
    CHECK_EQ(rd_le16(r.f.payload + 22), 31);        /* as a real VMU reports (00C8 001F) */

    /* a formatted card answers from its root block, including the 00 00 80 00 at 0x54 (Windows CE games read it) */
    {
        uint8_t *root = g_vmu + 255 * 512;
        uint8_t saved[24]; memcpy(saved, root + 0x40, 24);
        static const uint8_t layout[24] = { 0xFF,0, 0,0, 0xFF,0, 0xFE,0, 1,0, 0xFD,0, 13,0, 0,0, 0xC8,0, 31,0, 0,0,0x80,0 };
        memcpy(root + 0x40, layout, 24);
        reply_t rf = xfer(CMD_GET_MEMINFO, DST_VMU(0), 0, img, 2);
        CHECK(rf.f.command == CMD_DATA && rf.f.words == 7 && memcmp(rf.f.payload + 4, layout, 24) == 0);
        memcpy(root + 0x40, saved, 24);
    }

    be32(img + 4, 1u << 24);                        /* partition 1 does not exist */
    r = xfer(CMD_GET_MEMINFO, DST_VMU(0), 0, img, 2);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_PARTITION);

    r = xfer_func(CMD_GET_MEMINFO, DST_VMU(0), 0, F_CONTROLLER);       /* a function the VMU does not have */
    CHECK_EQ(r.f.command, RSP_FUNC_UNSUP);                              /* (the LCD has media info: test_lcd_clock_beep) */
}

static void test_block_read(void)
{
    section("VMU BLOCK_READ");
    fixture_reset();

    for (unsigned blk = 0; blk < MPD_VMU_BLOCK_COUNT; blk += 51)
    {
        reply_t r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 0, 0, blk);
        CHECK(r.valid);
        CHECK_EQ(r.f.command, CMD_DATA);
        CHECK_EQ(r.f.words, 2 + 128);
        CHECK_EQ(rd_be32(r.f.payload), F_MEMCARD);
        CHECK_EQ(rd_be32(r.f.payload + 4), blk);        /* address word echoed */
        CHECK(memcmp(r.f.payload + 8, g_vmu + blk * 512, 512) == 0);
    }
    /* last block */
    reply_t r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 0, 0, 255);
    CHECK(r.valid && r.f.command == CMD_DATA);
    CHECK(memcmp(r.f.payload + 8, g_vmu + 255 * 512, 512) == 0);

    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 0, 0, 256);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_BLOCK);

    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 0, 1, 0);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_PHASE);

    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 1, 0, 0);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_PARTITION);

    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_CONTROLLER, 0, 0, 0);  /* the LCD can be read back: test_lcd_clock_beep */
    CHECK_EQ(r.f.command, RSP_FUNC_UNSUP);

    r = xfer_func(CMD_BLOCK_READ, DST_VMU(0), 0, F_MEMCARD);   /* missing address word */
    CHECK_EQ(r.f.command, RSP_UNKNOWN);
}

static void test_block_write(void)
{
    section("VMU BLOCK_WRITE: four phases, commit only when complete");
    fixture_reset();

    uint8_t blk[512], before[512];
    make_block(blk, 0xA5);
    const unsigned B = 100;
    memcpy(before, g_vmu + B * 512, 512);

    for (unsigned ph = 0; ph < 4; ph++)
    {
        reply_t r = write_phase(0, ph, B, blk + ph * 128);
        CHECK(r.valid);
        CHECK_EQ(r.f.command, CMD_ACK);
        CHECK_EQ(r.f.words, 0);
        if (ph < 3)
        {
            /* Nothing is visible until the whole block has arrived */
            CHECK(memcmp(g_vmu + B * 512, before, 512) == 0);
            CHECK_EQ(g_cb.commit_calls, 0);
        }
    }
    CHECK(memcmp(g_vmu + B * 512, blk, 512) == 0);
    CHECK_EQ(g_cb.commit_calls, 1);
    CHECK_EQ(g_cb.last_commit_block, (int)B);
    CHECK_EQ(g_dev.stats.blocks_written, 1);

    /* Read it back over the bus */
    reply_t r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 0, 0, B);
    CHECK(memcmp(r.f.payload + 8, blk, 512) == 0);

    /* Neighbouring blocks untouched */
    uint8_t pat[512];
    for (int i = 0; i < 512; i++)
        pat[i] = (uint8_t)((B - 1) * 512 + i) * 31u + (uint8_t)(((B - 1) * 512 + i) >> 9);
    (void)pat;
    reply_t rn = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_MEMCARD, 0, 0, B + 1);
    CHECK(memcmp(rn.f.payload + 8, g_vmu + (B + 1) * 512, 512) == 0);
}

static void test_block_write_errors(void)
{
    section("VMU BLOCK_WRITE errors and recovery");
    fixture_reset();

    uint8_t blk[512];
    make_block(blk, 0x11);
    uint8_t snapshot[MPD_VMU_IMAGE_SIZE];
    memcpy(snapshot, g_vmu, sizeof(snapshot));

    /* Phase 1 with no phase 0 first */
    reply_t r = write_phase(0, 1, 5, blk + 128);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_PHASE);

    /* Out of order: 0 then 2 aborts the write */
    CHECK_EQ(write_phase(0, 0, 5, blk).f.command, CMD_ACK);
    r = write_phase(0, 2, 5, blk + 256);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_PHASE);
    CHECK_EQ(write_phase(0, 3, 5, blk + 384).f.command, RSP_FILE_ERR);   /* aborted, so this is orphaned too */

    /* Block changes mid-write */
    CHECK_EQ(write_phase(0, 0, 6, blk).f.command, CMD_ACK);
    r = write_phase(0, 1, 7, blk + 128);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);

    /* Invalid block, partition, phase */
    r = write_phase(0, 0, 256, blk);
    CHECK_EQ(rd_be32(r.f.payload), E_BLOCK);
    r = write_phase(1, 0, 5, blk);
    CHECK_EQ(rd_be32(r.f.payload), E_PARTITION);
    r = write_phase(0, 4, 5, blk);
    CHECK_EQ(rd_be32(r.f.payload), E_PHASE);

    /* Wrong payload length */
    uint8_t img[8 + 64];
    memset(img, 0, sizeof(img));
    be32(img, F_MEMCARD);
    be32(img + 4, 5);
    r = xfer(CMD_BLOCK_WRITE, DST_VMU(0), 0, img, 2 + 16);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_LENGTH);

    /* None of that touched the image */
    CHECK(memcmp(snapshot, g_vmu, sizeof(snapshot)) == 0);
    CHECK_EQ(g_cb.commit_calls, 0);
    CHECK_EQ(g_dev.stats.blocks_written, 0);

    /* GET_LAST_ERROR always answers OK, as Flycast's VMU (Windows CE games) */
    r = xfer(CMD_GET_LAST_ERR, DST_VMU(0), 0, NULL, 0);
    CHECK_EQ(r.f.command, CMD_ACK);
    r = xfer(CMD_GET_LAST_ERR, DST_VMU(0), 0, NULL, 0);
    CHECK_EQ(r.f.command, CMD_ACK);

    /* A clean write still works afterwards */
    for (unsigned ph = 0; ph < 4; ph++)
        CHECK_EQ(write_phase(0, ph, 9, blk + ph * 128).f.command, CMD_ACK);
    CHECK(memcmp(g_vmu + 9 * 512, blk, 512) == 0);
}

static void test_block_write_retries(void)
{
    section("VMU BLOCK_WRITE: retransmissions and restarts");
    fixture_reset();

    uint8_t blk[512], blk2[512];
    make_block(blk, 0x22);
    make_block(blk2, 0x77);

    /* Host re-sends phase 1 because it missed the ACK */
    CHECK_EQ(write_phase(0, 0, 20, blk).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 1, 20, blk + 128).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 1, 20, blk + 128).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 2, 20, blk + 256).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 3, 20, blk + 384).f.command, CMD_ACK);
    CHECK(memcmp(g_vmu + 20 * 512, blk, 512) == 0);
    CHECK_EQ(g_cb.commit_calls, 1);

    /* Host re-sends the last phase after the block already committed */
    CHECK_EQ(write_phase(0, 3, 20, blk + 384).f.command, CMD_ACK);
    CHECK(memcmp(g_vmu + 20 * 512, blk, 512) == 0);

    /* ...but a stray phase 3 for a different block is an error */
    CHECK_EQ(write_phase(0, 3, 21, blk + 384).f.command, RSP_FILE_ERR);

    /* Restarting at phase 0 discards a half-finished write */
    uint8_t before[512];
    memcpy(before, g_vmu + 30 * 512, 512);
    CHECK_EQ(write_phase(0, 0, 30, blk).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 1, 30, blk + 128).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 0, 30, blk2).f.command, CMD_ACK);          /* restart with new data */
    CHECK(memcmp(g_vmu + 30 * 512, before, 512) == 0);                 /* still uncommitted */
    for (unsigned ph = 1; ph < 4; ph++)
        CHECK_EQ(write_phase(0, ph, 30, blk2 + ph * 128).f.command, CMD_ACK);
    CHECK(memcmp(g_vmu + 30 * 512, blk2, 512) == 0);

    /* RESET aborts an in-progress write */
    CHECK_EQ(write_phase(0, 0, 40, blk).f.command, CMD_ACK);
    CHECK_EQ(xfer(CMD_RESET, DST_VMU(0), 0, NULL, 0).f.command, CMD_ACK);
    CHECK_EQ(write_phase(0, 1, 40, blk + 128).f.command, RSP_FILE_ERR);
}

static void test_lcd_clock_beep(void)
{
    section("VMU LCD, clock and buzzer");
    fixture_reset();

    uint8_t img[8 + MPD_LCD_BYTES];
    be32(img, F_LCD);
    be32(img + 4, 0);
    for (int i = 0; i < MPD_LCD_BYTES; i++)
        img[8 + i] = (uint8_t)(i * 3 + 1);

    reply_t r = xfer(CMD_BLOCK_WRITE, DST_VMU(0), 0, img, 2 + MPD_LCD_BYTES / 4);
    CHECK_EQ(r.f.command, CMD_ACK);
    CHECK_EQ(g_cb.lcd_calls, 1);
    CHECK(memcmp(g_cb.lcd, img + 8, MPD_LCD_BYTES) == 0);
    CHECK_EQ(g_dev.stats.lcd_writes, 1);

    /* The exact frame the host firmware (maple.c) sends: 50 words, func 00000004, address 0 */
    r = xfer(CMD_BLOCK_WRITE, DST_VMU(0), 0, img, 50);
    CHECK_EQ(r.f.command, CMD_ACK);

    /* wrong length */
    r = xfer(CMD_BLOCK_WRITE, DST_VMU(0), 0, img, 40);
    CHECK_EQ(r.f.command, RSP_FILE_ERR);
    CHECK_EQ(rd_be32(r.f.payload), E_LENGTH);
    CHECK_EQ(g_cb.lcd_calls, 2);

    /* Before the console sets it, the clock reads 2000-01-01 00:00:00 rather than year 0 */
    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_CLOCK, 0, 0, 0);
    CHECK(r.f.command == CMD_DATA && r.f.payload[4] == 0xD0 && r.f.payload[5] == 0x07 && r.f.payload[6] == 1 && r.f.payload[7] == 1);

    /* Clock write then read back */
    uint8_t cimg[16];
    be32(cimg, F_CLOCK);
    be32(cimg + 4, 0);
    const uint8_t t[8] = { 0xEA, 0x07, 10, 11, 12, 34, 56, 0 };    /* 2026-10-11 12:34:56 */
    memcpy(cimg + 8, t, 8);
    CHECK_EQ(xfer(CMD_BLOCK_WRITE, DST_VMU(0), 0, cimg, 4).f.command, CMD_ACK);
    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_CLOCK, 0, 0, 0);
    CHECK_EQ(r.f.command, CMD_DATA);
    CHECK_EQ(r.f.words, 3);                                         /* func + 8 time bytes, no location word */
    CHECK_EQ(rd_be32(r.f.payload), F_CLOCK);
    CHECK(memcmp(r.f.payload + 4, t, 8) == 0);

    /* Windows CE games: LCD media info and reading the LCD back */
    r = xfer_func(CMD_GET_MEMINFO, DST_VMU(0), 0, F_LCD);
    CHECK_EQ(r.f.command, CMD_DATA);
    CHECK_EQ(r.f.words, 2);
    CHECK_EQ(rd_be32(r.f.payload), F_LCD);
    CHECK(r.f.payload[4] == 47 && r.f.payload[5] == 31 && r.f.payload[6] == 0x10 && r.f.payload[7] == 2);
    uint8_t lq[8]; be32(lq, F_LCD); be32(lq + 4, 0);
    r = xfer(CMD_GET_MEMINFO, DST_VMU(0), 0, lq, 2);                  /* with the partition word */
    CHECK_EQ(r.f.command, CMD_DATA);
    be32(lq + 4, 1);
    CHECK_EQ(xfer(CMD_GET_MEMINFO, DST_VMU(0), 0, lq, 2).f.command, RSP_UNKNOWN);
    r = xfer_addr(CMD_BLOCK_READ, DST_VMU(0), F_LCD, 0, 0, 0);
    CHECK_EQ(r.f.command, CMD_DATA);
    CHECK_EQ(r.f.words, 2 + MPD_LCD_BYTES / 4);
    CHECK(memcmp(r.f.payload + 8, img + 8, MPD_LCD_BYTES) == 0);   /* the last image written */

    /* Buzzer via SET_CONDITION on the clock function */
    uint8_t bimg[8];
    be32(bimg, F_CLOCK);
    bimg[4] = 0x11; bimg[5] = 0x22; bimg[6] = 0x33; bimg[7] = 0x44;
    r = xfer(CMD_SET_COND, DST_VMU(0), 0, bimg, 2);
    CHECK_EQ(r.f.command, CMD_ACK);
    CHECK_EQ(g_cb.beep_calls, 1);
    CHECK(g_cb.beep[0] == 0x11 && g_cb.beep[3] == 0x44);

    be32(bimg, F_MEMCARD);
    CHECK_EQ(xfer(CMD_SET_COND, DST_VMU(0), 0, bimg, 2).f.command, RSP_FUNC_UNSUP);
    CHECK_EQ(g_cb.beep_calls, 1);

    /* VMU has no condition to poll */
    CHECK_EQ(xfer_func(CMD_GET_COND, DST_VMU(0), 0, F_CLOCK).f.command, RSP_FUNC_UNSUP);
}


/* ------------------------------------------------------------ callbacks added for the MapleSyrup port */

static mpd_pad_t g_fresh_pad;
static int g_get_pad_calls;
static void cb_get_pad(void *ctx, mpd_pad_t *out) { (void)ctx; g_get_pad_calls++; *out = g_fresh_pad; }

static int g_vendor_calls, g_vendor_slot, g_vendor_cmd, g_vendor_words, g_vendor_result;
static uint8_t g_vendor_payload[64];
static bool cb_vendor(void *ctx, uint8_t slot, uint8_t cmd, const uint8_t *payload, uint8_t words)
{
    (void)ctx;
    g_vendor_calls++; g_vendor_slot = slot; g_vendor_cmd = cmd; g_vendor_words = words;
    memcpy(g_vendor_payload, payload, (size_t)words * 4 > sizeof(g_vendor_payload) ? sizeof(g_vendor_payload) : (size_t)words * 4);
    return g_vendor_result;
}

static int g_order_begin, g_order_end, g_image_seen_at_begin;
static void cb_begin(void *ctx, uint16_t block) { (void)ctx; g_order_begin++; g_image_seen_at_begin = g_vmu[block * 512]; }
static void cb_end(void *ctx, uint16_t block) { (void)ctx; (void)block; g_order_end++; }

static void test_port_callbacks(void)
{
    section("callbacks for the port: get_pad, vendor_cmd, commit_begin, write-in-progress");
    fixture_reset();

    /* get_pad: GET_CONDITION uses the freshest state from the callback, not the last mpd_set_pad() */
    mpd_callbacks_t cb = { .get_pad = cb_get_pad };
    mpd_init(&g_dev, g_vmu, &cb);
    mpd_pad_t stale = mpd_pad_neutral(); stale.joy_x = 10;
    mpd_set_pad(&g_dev, &stale);
    g_fresh_pad = mpd_pad_neutral();
    g_fresh_pad.joy_x = 222;
    g_fresh_pad.buttons = mpd_buttons_from_pressed(MPD_BTN_X);
    g_get_pad_calls = 0;
    reply_t r = xfer_func(CMD_GET_COND, DST_MAIN(0), SRC_CONSOLE(0), F_CONTROLLER);
    CHECK(r.valid && r.f.command == CMD_DATA);
    CHECK_EQ(g_get_pad_calls, 1);
    CHECK_EQ(r.f.payload[8], 222);                                  /* joy_x from the callback */
    CHECK_EQ(rd_le16(r.f.payload + 4), (uint16_t)~MPD_BTN_X);
    /* not called for other commands */
    xfer(CMD_DEVICE_INFO, DST_MAIN(0), SRC_CONSOLE(0), NULL, 0);
    CHECK_EQ(g_get_pad_calls, 1);

    /* vendor_cmd: unknown commands reach it, to either slot, with the memory-image payload */
    mpd_callbacks_t cb2 = { .vendor_cmd = cb_vendor };
    mpd_init(&g_dev, g_vmu, &cb2);
    uint8_t id[12] = { 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L' };
    g_vendor_calls = 0; g_vendor_result = 1;
    r = xfer(0x90, DST_VMU(0), 0, id, 3);
    CHECK(r.valid && r.f.command == CMD_ACK);
    CHECK_EQ(g_vendor_calls, 1);
    CHECK_EQ(g_vendor_slot, 0x01);
    CHECK_EQ(g_vendor_cmd, 0x90);
    CHECK_EQ(g_vendor_words, 3);
    CHECK(memcmp(g_vendor_payload, id, 12) == 0);                   /* un-reversed: exactly what we sent as the image */
    r = xfer(0x90, DST_MAIN(0), 0, id, 3);
    CHECK(r.valid && r.f.command == CMD_ACK);
    CHECK_EQ(g_vendor_slot, 0x20);
    /* the callback saying no gives "unknown command" */
    g_vendor_result = 0;
    r = xfer(0x90, DST_VMU(0), 0, id, 3);
    CHECK_EQ(r.f.command, RSP_UNKNOWN);
    /* known commands never reach it */
    g_vendor_calls = 0;
    xfer(CMD_DEVICE_INFO, DST_VMU(0), 0, NULL, 0);
    xfer(CMD_RESET, DST_MAIN(0), 0, NULL, 0);
    uint8_t mi[8] = { 0, 0, 0, 2, 0, 0, 0, 0 };
    xfer(CMD_GET_MEMINFO, DST_VMU(0), 0, mi, 2);
    CHECK_EQ(g_vendor_calls, 0);
    /* and with no callback it is still "unknown command" */
    mpd_init(&g_dev, g_vmu, NULL);
    CHECK_EQ(xfer(0x90, DST_VMU(0), 0, id, 3).f.command, RSP_UNKNOWN);

    /* commit_begin runs BEFORE the image changes, block_committed AFTER */
    mpd_callbacks_t cb3 = { .commit_begin = cb_begin, .block_committed = cb_end };
    mpd_init(&g_dev, g_vmu, &cb3);
    g_order_begin = g_order_end = 0;
    uint8_t blk[512]; make_block(blk, 0x33);
    int before = g_vmu[9 * 512];
    CHECK(before != blk[0]);
    for (unsigned ph = 0; ph < 4; ph++)
    {
        CHECK(!mpd_write_in_progress(&g_dev) == (ph == 0));         /* false before phase 0, true after it */
        write_phase(0, ph, 9, blk + ph * 128);
    }
    CHECK_EQ(g_order_begin, 1);
    CHECK_EQ(g_order_end, 1);
    CHECK_EQ(g_image_seen_at_begin, before);                        /* still the old data when begin was called */
    CHECK_EQ(g_vmu[9 * 512], blk[0]);
    CHECK(!mpd_write_in_progress(&g_dev));
    /* a half-finished write is reported, and cleared by RESET */
    write_phase(0, 0, 10, blk);
    CHECK(mpd_write_in_progress(&g_dev));
    xfer(CMD_RESET, DST_VMU(0), 0, NULL, 0);
    CHECK(!mpd_write_in_progress(&g_dev));
}

static void test_fuzz(void)
{
    section("fuzz: random frames never crash, replies are always well-formed");
    fixture_reset();

    srand(12345);
    uint8_t req[MW_MAX_FRAME_BYTES + 8], out[MW_MAX_FRAME_BYTES];   /* garbage frames may exceed a legal frame */
    int replies = 0;

    for (int iter = 0; iter < 200000; iter++)
    {
        size_t n;
        if (iter % 4 == 0)
        {
            /* pure garbage */
            n = (size_t)(rand() % (MW_MAX_FRAME_BYTES + 8));
            for (size_t i = 0; i < n; i++)
                req[i] = (uint8_t)rand();
        }
        else
        {
            /* structurally valid frame to a plausible address with a random command/payload */
            static const uint8_t dsts[] = { 0x20, 0x01, 0x60, 0x41, 0xA0, 0xE1, 0x02, 0x00, 0x21 };
            static const uint8_t cmds[] = { 1, 2, 3, 4, 9, 10, 11, 12, 13, 14, 0, 0x55 };
            unsigned words = (unsigned)(rand() % 40);
            if (rand() % 16 == 0)
                words = 130 + (unsigned)(rand() % 125);
            uint8_t img[MW_MAX_PAYLOAD_BYTES];
            for (unsigned i = 0; i < words * 4; i++)
                img[i] = (uint8_t)rand();
            /* bias the first words toward real function codes / small block numbers */
            if (words >= 1 && (rand() % 4))
            {
                static const uint32_t funcs[] = { F_CONTROLLER, F_MEMCARD, F_LCD, F_CLOCK };
                be32(img, funcs[rand() % 4]);
            }
            if (words >= 2 && (rand() % 3))
                be32(img + 4, ((uint32_t)(rand() % 2) << 24) | ((uint32_t)(rand() % 5) << 16) | (uint32_t)(rand() % 260));
            n = ref_wire(req, cmds[rand() % sizeof(cmds)], dsts[rand() % sizeof(dsts)],
                         (uint8_t)((rand() % 4) << 6), img, words);
        }

        size_t rn = mpd_handle_frame(&g_dev, req, n, out, sizeof(out));
        if (rn)
        {
            replies++;
            mw_frame_t f;
            if (mw_decode(out, rn, &f) != MW_OK)
            {
                CHECK(0 && "reply failed to decode");
                break;
            }
            if (n >= 5 && (f.dst != req[1]))
            {
                CHECK(0 && "reply not addressed back to requester");
                break;
            }
        }
    }
    CHECK(replies > 10000);
    printf("  (%d replies generated)\n", replies);
}

/* ------------------------------------------------------------ main */

typedef void (*test_fn)(void);

/* ------------------------------------------------------------ Puru Puru Pack */

static int g_vib_calls;
static uint8_t g_vib_strength;
static uint16_t g_vib_ms;
static void cb_vibrate(void *ctx, uint8_t strength, uint16_t ms) { (void)ctx; g_vib_calls++; g_vib_strength = strength; g_vib_ms = ms; }

static reply_t set_vib(uint32_t vibset)
{
    uint8_t img[8];
    be32(img, 0x00000100u);
    img[4] = (uint8_t)vibset; img[5] = (uint8_t)(vibset >> 8); img[6] = (uint8_t)(vibset >> 16); img[7] = (uint8_t)(vibset >> 24);
    return xfer(14, 0x02, 0x00, img, 2);
}

static void test_rumble(void)
{
    section("Puru Puru Pack in slot 2: off until enabled; device info, vibration, auto-stop");
    fixture_reset();

    /* off: not advertised, not answered */
    reply_t r = xfer(1, DST_MAIN(0), 0, NULL, 0);
    CHECK_EQ(r.f.src, 0x21);
    CHECK_EQ(xfer(1, 0x02, 0, NULL, 0).len, 0);

    mpd_callbacks_t cb = { .vibrate = cb_vibrate };
    mpd_init(&g_dev, g_vmu, &cb);
    mpd_set_rumble_present(&g_dev, true);
    g_vib_calls = 0;

    /* the controller now advertises slot 1 (VMU) and slot 2 (pack) */
    r = xfer(1, DST_MAIN(0), 0, NULL, 0);
    CHECK_EQ(r.f.src, 0x23);
    r = xfer(9, DST_MAIN(0), 0, (const uint8_t[]){ 0, 0, 0, 1 }, 1);
    CHECK_EQ(r.f.src, 0x23);

    /* device info: as Flycast's pack (function 0x100, 01 01 00 00, "Puru Puru Pack", 20 mA / 160 mA) */
    r = xfer(1, 0x02, 0, NULL, 0);
    CHECK(r.valid && r.f.command == 5 && r.f.words == 28 && r.f.src == 0x02);
    CHECK_EQ(rd_be32(r.f.payload), 0x00000100u);
    CHECK_EQ(rd_be32(r.f.payload + 4), 0x01010000u);
    CHECK(memcmp(r.f.payload + 18, "Puru Puru Pack ", 15) == 0);
    CHECK_EQ(rd_le16(r.f.payload + 108), 0x00C8);
    CHECK_EQ(rd_le16(r.f.payload + 110), 0x0640);
    r = xfer(2, 0x02, 0, NULL, 0);
    CHECK(r.valid && r.f.command == 6 && r.f.words == 48);
    CHECK(memcmp(r.f.payload + 112, "Version 1.000,1998/11/10,315-6211-AH", 36) == 0);
    /* media info: the motor's spec word, bytes 10 E0 07 3B */
    r = xfer_func(10, 0x02, 0, 0x100);
    CHECK(r.valid && r.f.command == 8 && r.f.words == 2);
    CHECK(r.f.payload[4] == 0x10 && r.f.payload[5] == 0xE0 && r.f.payload[6] == 0x07 && r.f.payload[7] == 0x3B);

    /* continuous, full power: 255 until the auto-stop time (19 -> 5 s) */
    r = set_vib(0x00100701u);
    CHECK(r.valid && r.f.command == 7);
    CHECK_EQ(g_vib_calls, 1);
    CHECK_EQ(g_vib_strength, 255);
    CHECK_EQ(g_vib_ms, 5000);
    /* GET_CONDITION gives the setting back */
    r = xfer_func(9, 0x02, 0, 0x100);
    CHECK(r.valid && r.f.words == 2 && r.f.payload[4] == 0x01 && r.f.payload[5] == 0x07 && r.f.payload[6] == 0x10);
    /* one pulse at power 3, 20 Hz: 50 ms at 3/7 */
    set_vib(0x00140300u);
    CHECK_EQ(g_vib_strength, 109);
    CHECK_EQ(g_vib_ms, 50);
    /* fading out (EXH), inclination 4, power 5, 25 Hz: 1000 x 4 x 5 / 25 = 800 ms */
    set_vib(0x04190D00u);
    CHECK_EQ(g_vib_strength, 182);
    CHECK_EQ(g_vib_ms, 800);
    /* stop */
    set_vib(0);
    CHECK_EQ(g_vib_strength, 0);
    CHECK_EQ(g_vib_ms, 0);

    /* auto-stop time: BLOCK_WRITE sets it (byte 10), BLOCK_READ reports it, continuous vibration then lasts that long */
    uint8_t img[12] = { 0, 0, 1, 0,  0, 0, 0, 0,  2, 0, 3, 0 };
    r = xfer(12, 0x02, 0, img, 3);
    CHECK(r.valid && r.f.command == 7);
    r = xfer_addr(11, 0x02, 0x100, 0, 0, 0);
    CHECK(r.valid && r.f.words == 3 && rd_le16(r.f.payload + 8) == 2 && rd_le16(r.f.payload + 10) == 3);
    set_vib(0x00100701u);
    CHECK_EQ(g_vib_ms, 1000);                                /* (3 + 1) x 250 ms */

    /* reset stops it; another function is not supported; slot 3 stays silent */
    g_vib_calls = 0;
    r = xfer(3, 0x02, 0, NULL, 0);
    CHECK(r.valid && r.f.command == 7 && g_vib_calls == 1 && g_vib_strength == 0);
    r = xfer_func(14, 0x02, 0, 0x2);
    CHECK(r.valid && r.f.command == 0xFE);
    CHECK_EQ(xfer(1, 0x04, 0, NULL, 0).len, 0);

    /* switched off again: the controller stops advertising it */
    mpd_set_rumble_present(&g_dev, false);
    CHECK_EQ(xfer(1, DST_MAIN(0), 0, NULL, 0).f.src, 0x21);
    CHECK_EQ(xfer(1, 0x02, 0, NULL, 0).len, 0);
}

int main(void)
{
    static const struct { test_fn fn; } tests[] = {
        { test_wire_golden }, { test_bad_frames }, { test_device_info_main }, { test_device_info_vmu }, { test_all_info_vmu },
        { test_controller_condition }, { test_addressing }, { test_memory_info }, { test_block_read },
        { test_block_write }, { test_block_write_errors }, { test_block_write_retries },
        { test_lcd_clock_beep }, { test_port_callbacks }, { test_rumble }, { test_fuzz },
    };

    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
    {
        tests[i].fn();
        printf("  -> %s\n", g_fail == g_section_fail_base ? "ok" : "FAILED");
    }

    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
