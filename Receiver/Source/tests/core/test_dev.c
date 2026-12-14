/**
 * test_dev.c
 *
 * Tests for maple_rx_decode and the PIO responder (maple_dev.c), run against a fake PIO/GPIO/time layer.
 * The simulated console sends frames as the waveform the maple_tx program produces; the fake PIO feeds
 * the resulting RX FIFO words to the real responder code, which answers through the fake TX FIFO.
 *
 * What this does and does not prove: it checks the responder's sequencing and the framing/decoding
 * logic. It cannot check real bus electrical behaviour, the console's reply-timing window, or the PIO
 * programs themselves (those are modelled in wave_model.h from the .pio sources).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "maple_dev.h"
#include "maple_rx_decode.h"
#include "mpd.h"
#include "maple_wire.h"
#include "fake_hw.h"
#include "wave_model.h"

/* ------------------------------------------------------------ mini framework */

static int g_checks, g_fail, g_base;

#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static void section(const char *n) { printf("%s\n", n); g_base = g_fail; }

/* ------------------------------------------------------------ fixtures */

static uint8_t g_vmu[MPD_VMU_IMAGE_SIZE];
static mpd_t g_mpd;
static maple_dev_t g_m;
static maple_dev_config_t g_cfg;

static int g_lcd_calls;
static void cb_lcd(void *ctx, const uint8_t *b) { (void)ctx; (void)b; g_lcd_calls++; }

static void fixture(void)
{
    fake_reset();
    fake_now_us = 0;
    g_lcd_calls = 0;
    for (size_t i = 0; i < sizeof(g_vmu); i++)
        g_vmu[i] = (uint8_t)(i * 31u + (i >> 9));
    mpd_callbacks_t cb = { .lcd_write = cb_lcd };
    mpd_init(&g_mpd, g_vmu, &cb);
    maple_dev_config_default(&g_cfg);
    maple_dev_init(&g_m, &g_mpd, &g_cfg);
}

static size_t ref_wire(uint8_t *wire, uint8_t cmd, uint8_t dst, uint8_t src, const uint8_t *img, unsigned words)
{
    wire[0] = (uint8_t)words; wire[1] = src; wire[2] = dst; wire[3] = cmd;
    for (unsigned w = 0; w < words; w++)
        for (unsigned j = 0; j < 4; j++)
            wire[4 + w * 4 + j] = img[w * 4 + (3 - j)];
    uint8_t crc = 0;
    for (unsigned i = 0; i < 4 + words * 4; i++) crc ^= wire[i];
    wire[4 + words * 4] = crc;
    return 4 + words * 4 + 1;
}

static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

/* Queue a frame for the simulated console to send on the next RX arm */
static uint8_t g_states[WAVE_MAX_STATES];
static uint32_t g_words[WAVE_MAX_STATES / 4];
static size_t console_queue(const uint8_t *wire, size_t n)
{
    size_t ns = wave_tx_states(wire, n, g_states, sizeof(g_states));
    size_t nw = wave_rx_words(g_states, ns, g_words, sizeof(g_words) / sizeof(g_words[0]));
    fake_console_send_words(g_words, nw);
    return nw;
}

/* One responder cycle, with a guard so a hang shows up as a failure instead of blocking forever */
static bool step(void)
{
    fake_deadline_us = fake_now_us + 200000;
    bool r = maple_dev_step(&g_m);
    fake_deadline_us = 0;
    return r;
}

typedef struct { size_t len; int valid; mw_frame_t f; bool replied; } reply_t;

/* Console sends one frame; run one responder cycle; decode whatever the responder transmitted */
static reply_t xfer(uint8_t cmd, uint8_t dst, uint8_t src, const uint8_t *img, unsigned words)
{
    static uint8_t req[MW_MAX_FRAME_BYTES];
    reply_t r;
    memset(&r, 0, sizeof(r));
    size_t n = ref_wire(req, cmd, dst, src, img, words);
    console_queue(req, n);
    fake_tx_count = 0;
    fake_event_count = 0;
    r.replied = step();
    r.len = fake_tx_count;
    if (r.len)
        r.valid = (mw_decode(fake_tx_bytes, r.len, &r.f) == MW_OK);
    return r;
}

static uint32_t rd_be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

/* ------------------------------------------------------------ tests */

static void test_decoder(void)
{
    section("rx decoder: every frame length, via the modelled waveform");
    srand(7);
    static uint8_t img[MW_MAX_PAYLOAD_BYTES], wire[MW_MAX_FRAME_BYTES], out[MW_MAX_FRAME_BYTES];
    int done_early = 0;

    for (unsigned words = 0; words <= 255; words++)
    {
        for (unsigned i = 0; i < words * 4; i++) img[i] = (uint8_t)rand();
        size_t n = ref_wire(wire, (uint8_t)(rand() & 0xFF), (uint8_t)rand(), (uint8_t)rand(), img, words);

        size_t ns = wave_tx_states(wire, n, g_states, sizeof(g_states));
        size_t nw = wave_rx_words(g_states, ns, g_words, sizeof(g_words) / sizeof(g_words[0]));
        CHECK_EQ(nw, n + 1);                    /* the end sequence supplies the last word */

        mrx_t d;
        mrx_init(&d, out, sizeof(out));
        mrx_result_t r = MRX_MORE;
        size_t i;
        for (i = 0; i < nw; i++)
        {
            r = mrx_feed(&d, g_words[i]);
            if (r != MRX_MORE) break;
        }
        CHECK_EQ(r, MRX_DONE);
        if (i != nw - 1) done_early++;          /* must complete exactly on the last word, never sooner */
        CHECK_EQ(mrx_length(&d), n);
        CHECK(memcmp(out, wire, n) == 0);
    }
    CHECK_EQ(done_early, 0);

    /* start-of-packet validation */
    uint8_t buf[16];
    mrx_t d;
    mrx_init(&d, buf, sizeof(buf));
    CHECK_EQ(mrx_feed(&d, 0x00), MRX_BAD_START);
    CHECK_EQ(mrx_feed(&d, 0xFF), MRX_BAD_START);
    CHECK_EQ(mrx_feed(&d, 0x03), MRX_BAD_START);
    /* near misses: only 0x84..0x87 (1 0 0 0 0 1 x x) is a start */
    static const uint8_t near_miss[] = { 0x80, 0x81, 0x83, 0x88, 0x8C, 0x94, 0xC4, 0x04, 0xA4, 0x8F, 0x83 };
    for (size_t k = 0; k < sizeof(near_miss); k++)
        CHECK_EQ(mrx_feed(&d, near_miss[k]), MRX_BAD_START);
    for (uint8_t v = 0x84; v <= 0x87; v++)
    {
        mrx_reset(&d);
        CHECK_EQ(mrx_feed(&d, v), MRX_MORE);
    }
    mrx_reset(&d);
    CHECK_EQ(mrx_feed(&d, 0x84), MRX_MORE);
    mrx_reset(&d);
    CHECK_EQ(mrx_feed(&d, 0x84), MRX_MORE);
    CHECK_EQ(mrx_feed(&d, 0xFFFFFF03u), MRX_MORE);          /* only the low byte is used: length byte = 0 */
    CHECK_EQ(d.count, 1);
    CHECK_EQ(d.expected, 5);
    mrx_reset(&d);
    CHECK_EQ(mrx_feed(&d, 0x87), MRX_MORE);                 /* low 2 bits of the start word are data, not pattern */

    /* frame larger than the buffer */
    uint8_t small[8];
    mrx_init(&d, small, sizeof(small));
    uint8_t iw[8 * 4] = { 0 };
    uint8_t w5[MW_MAX_FRAME_BYTES];
    size_t n = ref_wire(w5, 1, 2, 3, iw, 8);                /* 37 bytes > 8 */
    size_t ns = wave_tx_states(w5, n, g_states, sizeof(g_states));
    size_t nw = wave_rx_words(g_states, ns, g_words, sizeof(g_words) / sizeof(g_words[0]));
    mrx_result_t r = MRX_MORE;
    for (size_t i = 0; i < nw && r == MRX_MORE; i++) r = mrx_feed(&d, g_words[i]);
    CHECK_EQ(r, MRX_OVERFLOW);
}

static void test_device_info(void)
{
    section("responder: DEVICE_INFO round trip");
    fixture();

    reply_t r = xfer(1, 0x20, 0x00, NULL, 0);
    CHECK(r.replied && r.valid);
    CHECK_EQ(r.f.command, 5);
    CHECK_EQ(r.f.words, 28);
    CHECK_EQ(r.f.src, 0x21);
    CHECK_EQ(r.f.dst, 0x00);
    CHECK_EQ(rd_be32(r.f.payload), 0x00000001);
    CHECK_EQ(fake_tx_bad_word, 0);              /* every FIFO word was byte << 24 */
    CHECK_EQ(g_m.stats.frames_rx, 1);
    CHECK_EQ(g_m.stats.frames_tx, 1);

    /* init claimed both state machines and restricted RX to the two Maple pins */
    extern int fake_claims;
    CHECK_EQ(fake_claims >= 2, 1);
    CHECK_EQ(g_cfg.rx_pio->sm[g_cfg.rx_sm].shiftctrl & 0x1F, 2);
    CHECK(g_cfg.rx_pio != g_cfg.tx_pio);                    /* the default puts RX and TX in different blocks */

    r = xfer(1, 0x01, 0x00, NULL, 0);
    CHECK(r.replied && r.valid);
    CHECK_EQ(r.f.src, 0x01);
    CHECK_EQ(rd_be32(r.f.payload), 0x0000000E);
}

static void test_sequencing(void)
{
    section("responder: hardware sequencing");
    fixture();

    /* Make the bus busy for a while so we can see the reply wait for idle */
    fake_bus_low_polls = 200;
    reply_t r = xfer(1, 0x20, 0x00, NULL, 0);
    CHECK(r.replied);

    /* First byte queued only after the bus had been idle for at least neutral_us */
    CHECK(fake_tx_first_byte_us - fake_bus_high_since >= g_cfg.neutral_us);

    /* Event order: arm, stop, lines high, outputs on, enable, first byte, ..., outputs released */
    int idx[8]; memset(idx, -1, sizeof(idx));
    for (size_t i = 0; i < fake_event_count; i++)
    {
        switch (fake_events[i])
        {
            case EV_RX_ARM: if (idx[0] < 0) idx[0] = (int)i; break;
            case EV_RX_STOP: if (idx[0] >= 0 && idx[2] < 0) idx[1] = (int)i; break;  /* rx_stop() before we transmit */
            case EV_TX_PINS_HIGH: if (idx[2] < 0) idx[2] = (int)i; break;
            case EV_TX_DIR_OUT: if (idx[3] < 0) idx[3] = (int)i; break;
            case EV_TX_ENABLE: if (idx[4] < 0) idx[4] = (int)i; break;
            case EV_TX_FIRST_BYTE: if (idx[5] < 0) idx[5] = (int)i; break;
            case EV_TX_DIR_IN: idx[6] = (int)i; break;
            default: break;
        }
    }
    for (int i = 0; i < 7; i++) CHECK(idx[i] >= 0);
    CHECK(idx[0] < idx[1]);     /* RX armed, then stopped as soon as the frame was in */
    CHECK(idx[1] < idx[2]);     /* RX stopped before we drive the bus (no decoding our own frame) */
    CHECK(idx[2] < idx[3]);     /* value high BEFORE outputs enabled: no glitch */
    CHECK(idx[3] < idx[4]);
    CHECK(idx[4] < idx[5]);
    CHECK(idx[5] < idx[6]);     /* released after the reply */
    /* ...and listening again at once (the console may send its next frame straight away): RX is started right after
     * the lines are released, inside the reply, not at the next step */
    CHECK(idx[6] + 1 < (int)fake_event_count && fake_events[idx[6] + 1] == EV_RX_ARM);
    CHECK(g_m.rx_live);
    /* interrupts were off while the frame came in and the reply went out, and are back on now */
    extern int fake_irq_off_depth, fake_irq_off_max;
    CHECK_EQ(fake_irq_off_max, 1);
    CHECK_EQ(fake_irq_off_depth, 0);

    /* A frame for something else: no outputs ever enabled */
    r = xfer(1, 0x02, 0x00, NULL, 0);
    CHECK(!r.replied);
    for (size_t i = 0; i < fake_event_count; i++)
        CHECK(fake_events[i] != EV_TX_DIR_OUT && fake_events[i] != EV_TX_ENABLE);
    CHECK_EQ(g_mpd.stats.frames_ignored, 1);
    CHECK_EQ(g_m.stats.frames_rx, 2);
    CHECK_EQ(g_m.stats.frames_tx, 1);

    /* A bus that never goes idle: do not drive it */
    fixture();
    fake_bus_low_polls = 0xFFFFFFFFu;
    r = xfer(1, 0x20, 0x00, NULL, 0);
    CHECK(!r.replied);
    CHECK_EQ(fake_tx_count, 0);
    CHECK_EQ(g_m.stats.bus_stuck, 1);
}

static void test_errors(void)
{
    section("responder: error handling and recovery");
    fixture();

    /* Garbage first word */
    uint32_t junk[] = { 0x00, 0x13, 0xFF };
    fake_console_send_words(junk, 3);
    CHECK(!step());
    CHECK_EQ(g_m.stats.bad_start, 1);

    /* Valid frame immediately afterwards is still handled */
    reply_t r = xfer(1, 0x20, 0x00, NULL, 0);
    CHECK(r.replied && r.valid);

    /* Frame that stops half way */
    uint8_t wire[16];
    size_t n = ref_wire(wire, 1, 0x20, 0x00, NULL, 0);
    size_t ns = wave_tx_states(wire, n, g_states, sizeof(g_states));
    size_t nw = wave_rx_words(g_states, ns, g_words, sizeof(g_words) / sizeof(g_words[0]));
    CHECK(nw >= 4);
    fake_console_send_words(g_words, 3);                    /* only the first 3 words arrive: truncated */
    fake_tx_count = 0;
    CHECK(!step());
    CHECK_EQ(g_m.stats.rx_timeouts, 1);
    CHECK_EQ(fake_tx_count, 0);
    r = xfer(1, 0x20, 0x00, NULL, 0);                       /* and we recover */
    CHECK(r.replied);

    /* RX FIFO overrun is reported and abandoned */
    fake_overrun_on_next_arm = 1;
    r = xfer(1, 0x20, 0x00, NULL, 0);
    CHECK(!r.replied);
    CHECK_EQ(g_m.stats.rx_overruns, 1);
    r = xfer(1, 0x20, 0x00, NULL, 0);
    CHECK(r.replied);

    /* Corrupted checksum: received, counted by the core, not answered */
    uint8_t w2[16];
    n = ref_wire(w2, 1, 0x20, 0x00, NULL, 0);
    w2[n - 1] ^= 0x40;
    console_queue(w2, n);
    fake_tx_count = 0;
    CHECK(!step());
    CHECK_EQ(g_mpd.stats.crc_errors, 1);
    CHECK_EQ(fake_tx_count, 0);
}

static void test_full_stack(void)
{
    section("responder: VMU save/load through the whole stack");
    fixture();

    /* Write block 77 in four phases, each its own bus transaction */
    uint8_t blk[512];
    for (int i = 0; i < 512; i++) blk[i] = (uint8_t)(0x5A + i * 3);
    for (unsigned ph = 0; ph < 4; ph++)
    {
        uint8_t img[8 + 128];
        be32(img, 2);
        be32(img + 4, ((uint32_t)ph << 16) | 77);
        memcpy(img + 8, blk + ph * 128, 128);
        reply_t r = xfer(12, 0x01, 0x00, img, 2 + 32);
        CHECK(r.replied && r.valid);
        CHECK_EQ(r.f.command, 7);               /* ACK */
    }
    CHECK(memcmp(g_vmu + 77 * 512, blk, 512) == 0);

    /* Read it back: a 525-byte reply must be streamed completely and intact */
    uint8_t rq[8];
    be32(rq, 2);
    be32(rq + 4, 77);
    reply_t r = xfer(11, 0x01, 0x00, rq, 2);
    CHECK(r.replied && r.valid);
    CHECK_EQ(r.len, 4 + 130 * 4 + 1);
    CHECK_EQ(r.f.command, 8);
    CHECK(memcmp(r.f.payload + 8, blk, 512) == 0);
    CHECK_EQ(fake_tx_bad_word, 0);

    /* The reply, seen by a console (modelled TX waveform -> RX decode), is byte-exact */
    size_t ns = wave_tx_states(fake_tx_bytes, r.len, g_states, sizeof(g_states));
    size_t nw = wave_rx_words(g_states, ns, g_words, sizeof(g_words) / sizeof(g_words[0]));
    uint8_t back[MW_MAX_FRAME_BYTES];
    mrx_t d;
    mrx_init(&d, back, sizeof(back));
    mrx_result_t mr = MRX_MORE;
    for (size_t i = 0; i < nw && mr == MRX_MORE; i++) mr = mrx_feed(&d, g_words[i]);
    CHECK_EQ(mr, MRX_DONE);
    CHECK_EQ(mrx_length(&d), r.len);
    CHECK(memcmp(back, fake_tx_bytes, r.len) == 0);

    /* LCD write: the exact 50-word frame the host firmware sends */
    uint8_t lcd[8 + 192];
    be32(lcd, 4); be32(lcd + 4, 0);
    for (int i = 0; i < 192; i++) lcd[8 + i] = (uint8_t)i;
    r = xfer(12, 0x01, 0x00, lcd, 50);
    CHECK(r.replied);
    CHECK_EQ(r.f.command, 7);
    CHECK_EQ(g_lcd_calls, 1);

    /* Stats were recorded */
    CHECK(g_m.stats.handler_us_max >= g_m.stats.handler_us_last);
    CHECK(g_m.stats.turnaround_us_max >= 1);
}

static void test_matches_core(void)
{
    section("responder: replies identical to calling the core directly (300 random frames)");
    fixture();

    static uint8_t vmu2[MPD_VMU_IMAGE_SIZE];
    static mpd_t ref;
    memcpy(vmu2, g_vmu, sizeof(vmu2));
    mpd_init(&ref, vmu2, NULL);

    srand(99);
    static uint8_t img[MW_MAX_PAYLOAD_BYTES], req[MW_MAX_FRAME_BYTES], expect[MW_MAX_FRAME_BYTES];
    int replies = 0;

    for (int iter = 0; iter < 300; iter++)
    {
        static const uint8_t dsts[] = { 0x20, 0x01, 0x60, 0x41, 0x02 };
        static const uint8_t cmds[] = { 1, 3, 9, 10, 11, 12, 13, 14, 0x55 };
        unsigned words = (unsigned)(rand() % 36);
        for (unsigned i = 0; i < words * 4; i++) img[i] = (uint8_t)rand();
        if (words >= 1) be32(img, (uint32_t[]){ 1, 2, 4, 8 }[rand() % 4]);
        if (words >= 2) be32(img + 4, ((uint32_t)(rand() % 4) << 16) | (uint32_t)(rand() % 258));
        uint8_t dst = dsts[rand() % 5], src = (uint8_t)(dst & 0xC0);
        size_t n = ref_wire(req, cmds[rand() % 9], dst, src, img, words);

        size_t en = mpd_handle_frame(&ref, req, n, expect, sizeof(expect));

        console_queue(req, n);
        fake_tx_count = 0;
        bool sent = step();

        CHECK_EQ(sent, en != 0);
        CHECK_EQ(fake_tx_count, en);
        CHECK(en == 0 || memcmp(fake_tx_bytes, expect, en) == 0);
        replies += en != 0;
    }
    CHECK(replies > 100);
    CHECK(memcmp(g_vmu, vmu2, sizeof(vmu2)) == 0);          /* identical VMU state afterwards */
    printf("  (%d replies compared)\n", replies);
}

int main(void)
{
    struct { void (*fn)(void); } tests[] = {
        { test_decoder }, { test_device_info }, { test_sequencing }, { test_errors },
        { test_full_stack }, { test_matches_core },
    };
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
    {
        tests[i].fn();
        extern int fake_irq_off_depth;
        CHECK_EQ(fake_irq_off_depth, 0);    /* every path (bad start, timeout, overrun, CRC, not for us, reply) turned them back on */
        printf("  -> %s\n", g_fail == g_base ? "ok" : "FAILED");
    }
    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
