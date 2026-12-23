/**
 * test_screen.c
 *
 * The receiver's OLED status screen (src/display/rx_screen.c) driving MapleSyrup's REAL oled.c (as patched by the port),
 * which talks I2C to a model of the controller chip (panel_model.c). Built twice: once for the SSD1306, once with
 * OLED_SH1106=1.
 *
 *   ./test_screen            run the checks
 *   ./test_screen DIR        also write the screens in docs/ as PBM files into DIR
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"                 /* MapleSyrup's own: OLED_SH1106 */
#include "display/oled.h"           /* MapleSyrup's own (patched) */
#include "display/rx_screen.h"
#include "display/rx_digits.h"
#include "panel_model.h"

/* the few SDK calls oled.c makes besides I2C */
void gpio_set_function(unsigned p, unsigned f) { (void)p; (void)f; }
void gpio_pull_up(unsigned p) { (void)p; }
void sleep_ms(uint32_t ms) { (void)ms; }
void busy_wait_us(uint64_t us) { (void)us; }
void gpio_init(unsigned p) { (void)p; }
void gpio_set_dir(unsigned p, bool out) { (void)p; (void)out; }
void gpio_put(unsigned p, bool v) { (void)p; (void)v; }
bool gpio_get(unsigned p) { (void)p; return true; }

static int g_checks, g_fail, g_base;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
static void section(const char *n) { printf("%s\n", n); g_base = g_fail; }
static void verdict(void) { printf("  -> %s\n", g_fail == g_base ? "ok" : "FAILED"); }

static const panel_kind_t KIND = OLED_SH1106 ? PANEL_SH1106 : PANEL_SSD1306;

static int fbpx(const uint8_t *fb, int x, int y) { return (fb[(y >> 3) * 128 + x] >> (y & 7)) & 1; }
static int count_px(const uint8_t *fb, int x0, int y0, int x1, int y1)
{
    int n = 0;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) n += fbpx(fb, x, y);
    return n;
}
static bool region_eq(const uint8_t *a, const uint8_t *b, int x0, int y0, int x1, int y1)
{
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) if (fbpx(a, x, y) != fbpx(b, x, y)) return false;
    return true;
}
static uint32_t hash_region(const uint8_t *fb, int x0, int y0, int x1, int y1)
{
    uint32_t h = 2166136261u;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { h ^= (uint32_t)fbpx(fb, x, y); h *= 16777619u; }
    return h;
}

static rx_screen_view_t base_view(void)
{
    rx_screen_view_t v;
    memset(&v, 0, sizeof(v));
    v.pad = RX_PAD_READY; v.sd = RX_SD_OK; v.bank = 0; v.blink_on = true;
    return v;
}

/* regions of the strip (see rx_screen.h) */
#define VMU_X1 95
#define PAD_MARK 120, 3, 126, 9
#define SD_MARK 120, 18, 126, 24
#define DIGIT_BOX 99, 41, 127, 60

/* ------------------------------------------------------------------ the driver (MapleSyrup's oled.c, patched) */

static void test_driver(void)
{
    section(OLED_SH1106 ? "oled.c on an SH1106: init clears the panel, spans land where they should"
                        : "oled.c on an SSD1306: init clears the panel, spans land where they should");
    panel_reset(KIND);
    oled_init();
    uint8_t vis[1024], want[1024];
    panel_visible(vis);
    memset(want, 0, sizeof(want));
    CHECK(memcmp(vis, want, 1024) == 0);              /* every byte of power-on noise is gone, so the data went in as data */
    CHECK_EQ(panel_bad_addr, 0);

    srand(7);
    for (int i = 0; i < 400; i++)
    {
        uint8_t page = (uint8_t)(rand() % 8), col = (uint8_t)(rand() % 128);
        uint8_t len = (uint8_t)(1 + rand() % (128 - col));
        uint8_t d[128];
        for (int k = 0; k < len; k++) d[k] = (uint8_t)rand();
        oled_write_span(page, col, d, len);
        memcpy(want + page * 128 + col, d, len);
    }
    panel_visible(vis);
    CHECK(memcmp(vis, want, 1024) == 0);

    /* edges and clipping */
    uint8_t ff[128]; memset(ff, 0xA5, sizeof(ff));
    oled_write_span(7, 127, ff, 1);   want[7 * 128 + 127] = 0xA5;
    oled_write_span(3, 120, ff, 50);  memset(want + 3 * 128 + 120, 0xA5, 8);    /* clipped at the right edge */
    oled_write_span(8, 0, ff, 10);                                              /* no page 8: ignored */
    oled_write_span(0, 0, ff, 0);                                               /* nothing */
    panel_visible(vis);
    CHECK(memcmp(vis, want, 1024) == 0);

    /* MapleSyrup's own full-screen calls still work after the data fix */
    uint8_t img[192]; memset(img, 0, sizeof(img)); img[0] = 0x80;               /* top-left VMU pixel */
    oled_clear();
    oled_show_vmu(img);
    CHECK_EQ(panel_pixel(40, 8), 1);                                            /* oled_show_vmu centres it at (40, 8) */
    CHECK_EQ(panel_pixel(41, 8), 0);
    verdict();
}

/* ------------------------------------------------------------------ rendering */

static void test_render_vmu(void)
{
    section("VMU image: 2x on the left, turned 180 degrees, pixel exact, never into the strip");
    uint8_t fb[1024], img[192];
    rx_screen_view_t v = base_view();

    /* one pixel at a time, at the corners and a few inside */
    static const int pts[][2] = { {0, 0}, {47, 0}, {0, 31}, {47, 31}, {13, 7}, {30, 20} };
    for (size_t i = 0; i < sizeof(pts) / sizeof(pts[0]); i++)
    {
        int x = pts[i][0], y = pts[i][1];
        memset(img, 0, sizeof(img));
        img[y * 6 + x / 8] = (uint8_t)(0x80u >> (x % 8));
        v.vmu = img;
        rx_screen_render(&v, fb);
        CHECK_EQ(count_px(fb, 0, 0, VMU_X1, 63), 4);
        int rx = 47 - x, ry = 31 - y;            /* the console's first byte is the bottom-right corner as seen */
        CHECK(fbpx(fb, 2 * rx, 2 * ry) && fbpx(fb, 2 * rx + 1, 2 * ry) && fbpx(fb, 2 * rx, 2 * ry + 1) && fbpx(fb, 2 * rx + 1, 2 * ry + 1));
    }

    /* a random image against a straightforward reference */
    srand(11);
    for (int i = 0; i < 192; i++) img[i] = (uint8_t)rand();
    rx_screen_render(&v, fb);
    int bad = 0;
    for (int y = 0; y < 64; y++) for (int x = 0; x <= VMU_X1; x++)
    {
        int sx = 47 - x / 2, sy = 31 - y / 2;
        bad += fbpx(fb, x, y) != ((img[sy * 6 + sx / 8] >> (7 - sx % 8)) & 1);
    }
    CHECK_EQ(bad, 0);

    /* the strip and divider do not depend on the image */
    uint8_t fb_blank[1024], fb_full[1024];
    v.vmu = NULL; rx_screen_render(&v, fb_blank);
    memset(img, 0xFF, sizeof(img)); v.vmu = img; rx_screen_render(&v, fb_full);
    CHECK(region_eq(fb_blank, fb_full, 96, 0, 127, 63));
    CHECK_EQ(count_px(fb_blank, 0, 0, VMU_X1, 63), 0);                         /* no image yet: blank */
    CHECK_EQ(count_px(fb_full, 0, 0, VMU_X1, 63), 96 * 64);
    CHECK_EQ(count_px(fb_full, 96, 0, 96, 63), 0);                             /* a clear column before the divider */
    verdict();
}

static void test_render_status(void)
{
    section("status strip: each controller and SD state looks different; bank digits 0-9; blinking");
    uint8_t fb[1024];
    rx_screen_view_t v = base_view();

    /* controller */
    uint32_t pad_h[3];
    v.pad = RX_PAD_NONE;    rx_screen_render(&v, fb); pad_h[0] = hash_region(fb, PAD_MARK);
    v.pad = RX_PAD_READY;   rx_screen_render(&v, fb); pad_h[1] = hash_region(fb, PAD_MARK);
    CHECK(pad_h[0] != pad_h[1]);
    CHECK(count_px(fb, PAD_MARK) > 0);
    v.pad = RX_PAD_LINKING; v.blink_on = true;  rx_screen_render(&v, fb); pad_h[2] = hash_region(fb, PAD_MARK);
    CHECK_EQ(pad_h[2], pad_h[1]);                                               /* linking = blinking tick */
    v.blink_on = false; rx_screen_render(&v, fb);
    CHECK_EQ(count_px(fb, PAD_MARK), 0);
    CHECK(count_px(fb, 99, 2, 113, 10) > 60);                                   /* the pad icon itself is always there */
    v = base_view();

    /* SD */
    rx_sd_t states[] = { RX_SD_NONE, RX_SD_OK, RX_SD_UNSAVED, RX_SD_WRITING, RX_SD_READING, RX_SD_ERROR };
    uint32_t sd_h[6];
    for (int i = 0; i < 6; i++) { v.sd = states[i]; rx_screen_render(&v, fb); sd_h[i] = hash_region(fb, SD_MARK);
                                  CHECK(count_px(fb, SD_MARK) > 0); }
    int distinct = 1;
    for (int i = 0; i < 6; i++) for (int j = 0; j < i; j++) distinct &= sd_h[i] != sd_h[j];
    CHECK(distinct);
    v.sd = RX_SD_ERROR; v.blink_on = false; rx_screen_render(&v, fb);
    CHECK_EQ(count_px(fb, SD_MARK), 0);
    CHECK(count_px(fb, 102, 15, 111, 26) > 30);                                 /* the card icon is always there */
    v = base_view();

    /* bank digits: all different, each drawn from the font, inside the box */
    uint32_t dh[10];
    for (int d = 0; d < 10; d++)
    {
        v.bank = (uint8_t)d; rx_screen_render(&v, fb); dh[d] = hash_region(fb, DIGIT_BOX);
        int lit = 0; for (int r = 0; r < RX_DIGIT_H; r++) lit += __builtin_popcount(rx_digits[d][r]);
        CHECK_EQ(count_px(fb, DIGIT_BOX), lit);
    }
    distinct = 1;
    for (int i = 0; i < 10; i++) for (int j = 0; j < i; j++) distinct &= dh[i] != dh[j];
    CHECK(distinct);
    CHECK(count_px(fb, 102, 33, 124, 39) > 40);                                 /* "BANK" */

    /* switching: the NEW bank, blinking */
    v.bank = 2; v.switching = true; v.next_bank = 3; v.blink_on = true; rx_screen_render(&v, fb);
    CHECK_EQ(hash_region(fb, DIGIT_BOX), dh[3]);
    v.blink_on = false; rx_screen_render(&v, fb);
    CHECK_EQ(count_px(fb, DIGIT_BOX), 0);

    /* the ten marks: a 2x2 square for a bank with saves, one dot for an empty one */
    v = base_view(); v.banks_known = true; v.banks_used = 1u << 0 | 1u << 9; rx_screen_render(&v, fb);
    CHECK_EQ(count_px(fb, 99, 61, 127, 63), 2 * 4 + 8);
    CHECK_EQ(count_px(fb, 99, 62, 100, 63), 4); CHECK_EQ(count_px(fb, 126, 62, 127, 63), 4); CHECK_EQ(count_px(fb, 102, 62, 103, 63), 1);
    uint32_t bank_word = hash_region(fb, 99, 33, 127, 39);
    v.bank = 4; rx_screen_render(&v, fb); CHECK(hash_region(fb, 99, 33, 127, 39) != bank_word);       /* "EMPTY" for "BANK" */
    v.switching = true; v.next_bank = 9; rx_screen_render(&v, fb); CHECK(hash_region(fb, 99, 33, 127, 39) == bank_word);
    /* a notice takes the place of the VMU picture, and leaves the strip alone */
    static uint8_t dark[192]; memset(dark, 0xFF, sizeof(dark));
    v = base_view(); v.vmu = dark; v.notice = RX_NOTICE_FIX_ON; rx_screen_render(&v, fb);
    int on = count_px(fb, 0, 0, 95, 63); CHECK(on > 100 && on < 700);
    v.notice = RX_NOTICE_FIX_OFF; rx_screen_render(&v, fb); CHECK(count_px(fb, 0, 0, 95, 63) != on && count_px(fb, DIGIT_BOX) > 0);

    /* nothing is drawn off the strip's right edge or under the separator lines by the strip artwork */
    v = base_view(); v.bank = 8; rx_screen_render(&v, fb);
    CHECK_EQ(count_px(fb, 98, 0, 98, 63), 0);
    CHECK_EQ(count_px(fb, 99, 12, 127, 13), 0);
    CHECK_EQ(count_px(fb, 99, 28, 127, 30), 0);
    CHECK_EQ(count_px(fb, 99, 32, 127, 32), 0);
    CHECK_EQ(count_px(fb, 99, 61, 127, 63), 0);                                 /* no marks while the banks are not known */
    verdict();
}

/* ------------------------------------------------------------------ state */

static vmu_store_status_t st_ok(void)
{
    vmu_store_status_t s; memset(&s, 0, sizeof(s));
    s.sd_available = true; s.saves = 5; s.loads = 2;
    return s;
}

static void test_sd_state(void)
{
    section("SD state: no card > error > recent read/write > unsaved > ok; the arrow lasts 600 ms");
    vmu_store_status_t s = st_ok();
    uint32_t t = 1000;
    CHECK_EQ(rx_screen_sd_state(&s, t), RX_SD_OK);                     /* the first call learns the counters: no arrow */
    s.dirty = true;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_UNSAVED);
    s.dirty = false; s.saves++;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_WRITING);
    CHECK_EQ(rx_screen_sd_state(&s, t += 580), RX_SD_WRITING);
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_OK);
    s.loads++;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_READING);
    s.dirty = true;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_READING);           /* activity beats "unsaved" while it lasts */
    CHECK_EQ(rx_screen_sd_state(&s, t += 700), RX_SD_UNSAVED);
    s.sd_error = true;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_ERROR);
    s.saves++;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_ERROR);             /* an error is not hidden by activity */
    s.sd_available = false;
    CHECK_EQ(rx_screen_sd_state(&s, t += 20), RX_SD_NONE);
    CHECK_EQ(rx_screen_sd_state(&s, t += 700), RX_SD_NONE);           /* the arrow from the error case runs out */
    s = st_ok(); s.saves = 7; s.loads = 3;                             /* the same counters as before: no new activity */
    t = 0xFFFFFF00u;                                                     /* the millisecond clock wrapping */
    CHECK_EQ(rx_screen_sd_state(&s, t), RX_SD_OK);
    s.saves++;
    CHECK_EQ(rx_screen_sd_state(&s, t), RX_SD_WRITING);
    CHECK_EQ(rx_screen_sd_state(&s, t + 500), RX_SD_WRITING);           /* across the wrap */
    CHECK_EQ(rx_screen_sd_state(&s, t + 700), RX_SD_OK);
    verdict();
}

static void test_pads(void)
{
    section("controller: none / linking / ready, from Bluepad32's connect, ready and disconnect callbacks");
    int a, b, c[8];
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_NONE);
    rx_screen_pad_connected(&a);
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_LINKING);
    rx_screen_pad_ready(&a);
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_READY);
    rx_screen_pad_connected(&b);
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_READY);                      /* one ready pad is enough */
    rx_screen_pad_disconnected(&a);
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_LINKING);
    rx_screen_pad_disconnected(&a);                                     /* twice: harmless */
    rx_screen_pad_disconnected(&c[0]);                                  /* never seen: harmless */
    rx_screen_pad_disconnected(NULL);
    rx_screen_pad_disconnected(&b);
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_NONE);
    rx_screen_pad_ready(&a);                                            /* ready without a connect first still counts */
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_READY);
    rx_screen_pad_disconnected(&a);
    for (int i = 0; i < 8; i++) rx_screen_pad_connected(&c[i]);         /* more pads than slots */
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_LINKING);
    for (int i = 0; i < 8; i++) rx_screen_pad_disconnected(&c[i]);
    CHECK_EQ(rx_screen_pad_state(), RX_PAD_NONE);
    verdict();
}

/* ------------------------------------------------------------------ the task, through the real driver and panel */

static rx_screen_view_t view_for(const uint8_t *img, const vmu_store_status_t *s, uint32_t now)
{
    rx_screen_view_t v;
    v.vmu = img; v.pad = rx_screen_pad_state(); v.bank = s->bank; v.switching = s->switching; v.next_bank = s->next_bank;
    v.blink_on = ((now / RX_SCREEN_BLINK_MS) & 1u) == 0;
    v.sd = s->sd_available ? (s->sd_error ? RX_SD_ERROR : (s->dirty ? RX_SD_UNSAVED : RX_SD_OK)) : RX_SD_NONE;
    return v;
}

static bool panel_shows(const rx_screen_view_t *v)
{
    uint8_t want[1024], vis[1024];
    rx_screen_render(v, want);
    panel_visible(vis);
    return memcmp(want, vis, 1024) == 0;
}

static void test_task(void)
{
    section("task: the panel ends up showing exactly the render; only changes are sent, at most 4 pages per call");
    panel_reset(KIND);
    oled_init();
    rx_screen_invalidate();
    vmu_store_status_t s = st_ok();
    s.saves = 100; s.loads = 100;           /* new counter values: let the activity arrow run out before comparing */
    uint8_t img[192];
    srand(3);
    for (int i = 0; i < 192; i++) img[i] = (uint8_t)rand();
    uint32_t t = 0;                          /* blink phase "on" for the first 400 ms */

    rx_screen_task(img, &s, t);
    rx_screen_task(img, &s, t + 1000);       /* clear the arrow, then let it settle */
    t = 2000;
    for (int i = 0; i < 4; i++) rx_screen_task(img, &s, t);
    rx_screen_view_t v = view_for(img, &s, t);
    CHECK(panel_shows(&v));

    /* nothing changed: no I2C traffic at all */
    long b0 = panel_bytes;
    for (int i = 0; i < 10; i++) rx_screen_task(img, &s, t);
    CHECK_EQ(panel_bytes - b0, 0);

    /* one VMU pixel: two columns of one page */
    long d0 = panel_data_bytes;
    img[10 * 6 + 2] ^= 0x10;                 /* x = 19, y = 10 -> columns 38-39, page 2 */
    rx_screen_task(img, &s, t);
    CHECK_EQ(panel_data_bytes - d0, 2);
    v = view_for(img, &s, t);
    CHECK(panel_shows(&v));

    /* everything changes: at most 4 pages per call, all 8 within 2 calls */
    rx_screen_invalidate();
    d0 = panel_data_bytes;
    rx_screen_task(img, &s, t);
    CHECK_EQ(panel_data_bytes - d0, 4 * 128);
    rx_screen_task(img, &s, t);
    CHECK_EQ(panel_data_bytes - d0, 8 * 128);
    rx_screen_task(img, &s, t);
    CHECK_EQ(panel_data_bytes - d0, 8 * 128);
    CHECK(panel_shows(&v));

    /* a VMU animation changing every page every call: no page is starved */
    int stale_max = 0, stale[8] = {0};
    for (int frame = 0; frame < 30; frame++)
    {
        for (int i = 0; i < 192; i++) img[i] = (uint8_t)(i * 7 + frame * 13);
        uint8_t before[1024], after[1024];
        panel_visible(before);
        rx_screen_task(img, &s, t);
        panel_visible(after);
        for (int p = 0; p < 8; p++)
        {
            stale[p] = memcmp(before + p * 128, after + p * 128, 96) ? 0 : stale[p] + 1;
            if (stale[p] > stale_max) stale_max = stale[p];
        }
    }
    CHECK(stale_max <= 1);                   /* every page refreshed at least every other call */
    for (int i = 0; i < 3; i++) rx_screen_task(img, &s, t);
    v = view_for(img, &s, t);
    CHECK(panel_shows(&v));

    /* a bank switch, then the bank: the blink is seen on the panel */
    s.switching = true; s.next_bank = 5;
    for (int i = 0; i < 3; i++) rx_screen_task(img, &s, 2000);          /* blink phase off */
    v = view_for(img, &s, 2000); CHECK(panel_shows(&v));
    for (int i = 0; i < 3; i++) rx_screen_task(img, &s, 2400);          /* blink phase on */
    v = view_for(img, &s, 2400); CHECK(panel_shows(&v));
    s.switching = false; s.bank = 5;
    for (int i = 0; i < 3; i++) rx_screen_task(img, &s, 2400);
    v = view_for(img, &s, 2400); CHECK(panel_shows(&v));
    CHECK_EQ(panel_bad_addr, 0);
    verdict();
}

/* ------------------------------------------------------------------ screenshots for the README */

/* the OLED drops out and comes back: set up again without a restart, everything redrawn; and while it is away nothing is slow */
static void test_unplugged(void)
{
    section("an OLED that stops answering is started again every 3 s, and redrawn in full");
    panel_unplugged = false; panel_reset(KIND);
    CHECK(oled_init());
    rx_screen_invalidate();
    vmu_store_status_t st; memset(&st, 0, sizeof(st)); st.sd_available = true; st.bank = 5;
    uint32_t t = 100000;
    for (int i = 0; i < 20; i++) rx_screen_task(NULL, &st, t += 20);
    uint8_t want[1024], now[1024];
    panel_unplugged = true;
    st.bank = 6;
    rx_screen_task(NULL, &st, t += 20);
    CHECK(!oled_ready());
    long n = panel_transfers;
    for (int i = 0; i < 300; i++) rx_screen_task(NULL, &st, t += 20);           /* 6 s: two or three questions, no more */
    CHECK(panel_transfers - n >= 1 && panel_transfers - n <= 3);
    CHECK(rx_screen_last_view()->bank == 6);                                    /* the mirror still gets the news */
    panel_reset(KIND);                                                          /* back, with power-on noise in it */
    panel_unplugged = false; st.bank = 5;
    for (int i = 0; i < 200; i++) rx_screen_task(NULL, &st, t += 20);
    panel_visible(now);
    rx_screen_render(rx_screen_last_view(), want);
    CHECK(oled_ready() && memcmp(want, now, 1024) == 0);
    verdict();
}

static void test_version(const char *dir)
{
    section("the version is shown for 4 s from the first call, then the normal screen");
    panel_reset(KIND); oled_init(); rx_screen_invalidate();
    vmu_store_status_t st; memset(&st, 0, sizeof(st)); st.sd_available = true;
    uint8_t vis[1024];
    rx_screen_show_version("2026.12.23");
    uint32_t t = 7000;
    for (int i = 0; i < 100; i++) rx_screen_task(NULL, &st, t += 20);
    panel_visible(vis);
    CHECK(rx_screen_version() != NULL);
    CHECK(count_px(vis, 0, 32, 127, 47) > 150 && count_px(vis, 0, 8, 127, 15) > 100 && count_px(vis, 0, 56, 127, 63) == 0);
    if (dir) { char p[300]; snprintf(p, sizeof(p), "%s/screen_version.pgm", dir); FILE *f = fopen(p, "wb");
               if (f) { fprintf(f, "P5 128 64 255\n"); for (int y = 0; y < 64; y++) for (int x = 0; x < 128; x++) fputc(fbpx(vis, x, y) ? 232 : 16, f); fclose(f); } }
    for (int i = 0; i < 120; i++) rx_screen_task(NULL, &st, t += 20);
    uint8_t want[1024]; rx_screen_render(rx_screen_last_view(), want); panel_visible(vis);
    CHECK(rx_screen_version() == NULL && memcmp(vis, want, 1024) == 0);
    rx_screen_show_version("2026.12.23.2");                                     /* longer: small letters, still inside */
    for (int i = 0; i < 50; i++) rx_screen_task(NULL, &st, t += 20);
    panel_visible(vis);
    CHECK(count_px(vis, 0, 32, 127, 39) > 60 && count_px(vis, 0, 40, 127, 63) == 0);
    rx_screen_show_version(NULL);
    verdict();
}

static void dump(const char *dir, const char *name, const rx_screen_view_t *v)
{
    uint8_t fb[1024];
    rx_screen_render(v, fb);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.pbm", dir, name);
    FILE *f = fopen(path, "w");
    if (!f) { perror(path); return; }
    fprintf(f, "P1\n128 64\n");
    for (int y = 0; y < 64; y++) { for (int x = 0; x < 128; x++) fputc(fbpx(fb, x, y) ? '1' : '0', f); fputc('\n', f); }
    fclose(f);
}

static void make_vmu_demo(uint8_t img[192])
{
    /* an original test card: a border, a clock face and "OK", nothing from any game */
    memset(img, 0, 192);
    #define SET(x, y) img[(y) * 6 + (x) / 8] |= (uint8_t)(0x80u >> ((x) % 8))
    for (int x = 0; x < 48; x++) { SET(x, 0); SET(x, 31); }
    for (int y = 0; y < 32; y++) { SET(0, y); SET(47, y); }
    for (int a = 0; a < 360; a += 6)
    {
        double r = a * 3.14159265 / 180.0;
        int x = 15 + (int)(10.0 * __builtin_cos(r) + 0.5 * (__builtin_cos(r) > 0 ? 1 : -1));
        int y = 16 + (int)(10.0 * __builtin_sin(r) + 0.5 * (__builtin_sin(r) > 0 ? 1 : -1));
        SET(x, y);
    }
    for (int i = 0; i < 7; i++) SET(15, 16 - i);
    for (int i = 0; i < 5; i++) SET(15 + i, 16);
    static const char *ok[] = { ".###..#..#", "#...#.#.#.", "#...#.##..", "#...#.#.#.", ".###..#..#" };
    for (int y = 0; y < 5; y++) for (int x = 0; ok[y][x]; x++) if (ok[y][x] == '#') SET(31 + x, 14 + y);
    #undef SET
    /* the console sends it turned 180 degrees (see rx_screen.c), so turn it the same way */
    uint8_t up[192];
    memcpy(up, img, 192);
    memset(img, 0, 192);
    for (int y = 0; y < 32; y++) for (int x = 0; x < 48; x++)
        if ((up[y * 6 + x / 8] >> (7 - x % 8)) & 1)
            img[(31 - y) * 6 + (47 - x) / 8] |= (uint8_t)(0x80u >> ((47 - x) % 8));
}

static void screenshots(const char *dir)
{
    uint8_t img[192];
    make_vmu_demo(img);
    rx_screen_view_t v = base_view();
    v.vmu = img; v.bank = 3;
    dump(dir, "screen_ready", &v);
    v.sd = RX_SD_UNSAVED; dump(dir, "screen_unsaved", &v);
    v.sd = RX_SD_WRITING; dump(dir, "screen_saving", &v);
    v.sd = RX_SD_OK; v.switching = true; v.next_bank = 4; dump(dir, "screen_switching", &v);
    v = base_view(); v.vmu = NULL; v.pad = RX_PAD_NONE; v.sd = RX_SD_NONE; dump(dir, "screen_nothing", &v);
    v = base_view(); v.vmu = img; v.bank = 3; v.banks_known = true; v.banks_used = 0x20B; dump(dir, "screen_banks", &v);
    v.bank = 4; dump(dir, "screen_empty", &v);
    v.notice = RX_NOTICE_FIX_OFF; dump(dir, "screen_fix", &v);
    v = base_view(); v.vmu = img; v.bank = 7; v.sd = RX_SD_ERROR; v.pad = RX_PAD_LINKING; dump(dir, "screen_error", &v);
}

int main(int argc, char **argv)
{
    test_driver();
    test_render_vmu();
    test_render_status();
    test_sd_state();
    test_pads();
    test_task();
    test_unplugged();
    test_version(argc > 1 ? argv[1] : NULL);
    if (argc > 1)
        screenshots(argv[1]);
    printf("\n%d checks, %d failures (%s)\n", g_checks, g_fail, OLED_SH1106 ? "SH1106" : "SSD1306");
    return g_fail ? 1 : 0;
}
