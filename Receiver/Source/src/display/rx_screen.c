/**
 * rx_screen.c: the receiver's OLED. See rx_screen.h for the layout.
 *
 * The view (what to show) is built for every kind of screen, as the mirror gets it too. Only the OLED build then draws it: into
 * s_fb, compared with s_panel (what the OLED shows now), and the differences are sent.
 */

#include "display/rx_screen.h"
#include "display/oled.h"

#include <string.h>

/* ---------------------------------------------------------------- controller state (written from BTstack context) */

static const void *volatile s_dev[RX_SCREEN_MAX_PADS];
static volatile uint8_t     s_ready[RX_SCREEN_MAX_PADS];

/* Up to four pads: each has a slot from connecting to disconnecting. -1 if none is found. */
static int slot_of(const void *dev)
{
    for (int i = 0; i < RX_SCREEN_MAX_PADS; i++)
        if (s_dev[i] == dev)
            return i;
    return -1;
}
/* This pad's slot, or a free one */
static int slot_for(const void *dev)
{
    int i = slot_of(dev);
    if (i < 0)
        i = slot_of(NULL);
    if (i >= 0)
        s_dev[i] = dev;
    return i;
}

void rx_screen_pad_connected(const void *dev)
{
    int i = dev ? slot_for(dev) : -1;
    if (i >= 0) s_ready[i] = 0;
}
void rx_screen_pad_ready(const void *dev)
{
    int i = dev ? slot_for(dev) : -1;
    if (i >= 0) s_ready[i] = 1;
}
void rx_screen_pad_disconnected(const void *dev)
{
    int i = dev ? slot_of(dev) : -1;
    if (i >= 0) { s_ready[i] = 0; s_dev[i] = NULL; }
}
rx_pad_t rx_screen_pad_state(void)
{
    rx_pad_t p = RX_PAD_NONE;
    for (int i = 0; i < RX_SCREEN_MAX_PADS; i++)
    {
        if (s_dev[i] && s_ready[i]) return RX_PAD_READY;
        if (s_dev[i]) p = RX_PAD_LINKING;
    }
    return p;
}

static char              s_pad_name[24];
static volatile uint8_t   s_pad_battery;
static volatile uint32_t  s_pad_reports;

void rx_screen_pad_report(const char *name, uint8_t battery)
{
    if (name && strncmp(s_pad_name, name, sizeof(s_pad_name) - 1) != 0)
    {
        strncpy(s_pad_name, name, sizeof(s_pad_name) - 1);     /* only on a change of pad: a torn read shows one odd frame */
        s_pad_name[sizeof(s_pad_name) - 1] = '\0';
    }
    s_pad_battery = battery;
    s_pad_reports++;
}

void rx_screen_pad_info(rx_pad_info_t *out)
{
    memcpy(out->name, s_pad_name, sizeof(out->name));
    out->name[sizeof(out->name) - 1] = '\0';
    out->battery = s_pad_battery;
    out->reports = s_pad_reports;
}

/* ---------------------------------------------------------------- SD state */

static bool     s_counts_known;
static uint32_t s_saves, s_loads;
static rx_sd_t  s_activity = RX_SD_OK;     /* RX_SD_OK = no arrow */
static uint32_t s_activity_until;

rx_sd_t rx_screen_sd_state(const vmu_store_status_t *st, uint32_t now_ms)
{
    if (!s_counts_known)
    {
        s_counts_known = true;
        s_saves = st->saves;
        s_loads = st->loads;
    }
    if (st->saves != s_saves) { s_saves = st->saves; s_activity = RX_SD_WRITING; s_activity_until = now_ms + RX_SCREEN_ACTIVITY_MS; }
    if (st->loads != s_loads) { s_loads = st->loads; s_activity = RX_SD_READING; s_activity_until = now_ms + RX_SCREEN_ACTIVITY_MS; }

    if (s_activity != RX_SD_OK && (int32_t)(s_activity_until - now_ms) <= 0)
        s_activity = RX_SD_OK;                  /* expired: off for good, so a stale deadline can't return after a wrap */

    if (!st->sd_available)
        return RX_SD_NONE;
    if (st->sd_error)
        return RX_SD_ERROR;
    if (s_activity != RX_SD_OK)
        return s_activity;
    if (st->dirty)
        return RX_SD_UNSAVED;
    return RX_SD_OK;
}

/* ---------------------------------------------------------------- push to the panel */

static uint8_t s_fb[RX_SCREEN_BYTES];       /* what should be on the panel */
static uint8_t s_panel[RX_SCREEN_BYTES];    /* what we last sent */
static uint8_t s_page_valid;                /* bit p: s_panel page p matches the panel */
static uint8_t s_next_page;

void rx_screen_invalidate(void) { s_page_valid = 0; }

static rx_screen_view_t s_last_view;
const rx_screen_view_t *rx_screen_last_view(void) { return &s_last_view; }

/* ---- the version, for the first seconds ---- */

static const char *s_version;               /* NULL: not (or no longer) shown */
static bool        s_version_timing;
static uint32_t    s_version_from;

void rx_screen_show_version(const char *version) { s_version = version; s_version_timing = false; }
const char *rx_screen_version(void)              { return s_version; }

static void text(int x, int page, const char *t, bool big)      /* big: double size, two pages high */
{
    for (; *t; t++, x += big ? 12 : 6)
    {
        const uint8_t *g = oled_glyph(*t);
        for (int c = 0; c < 5; c++)
            for (int bit = 0; bit < 7; bit++)
                if (g[c] >> bit & 1)
                    for (int k = 0; k < (big ? 4 : 1); k++)
                    {
                        int px = big ? x + c * 2 + (k & 1) : x + c, py = page * 8 + (big ? bit * 2 + (k >> 1) : bit);
                        if (px < RX_SCREEN_W && py < RX_SCREEN_H)
                            s_fb[(py >> 3) * RX_SCREEN_W + px] |= (uint8_t)(1u << (py & 7));
                    }
    }
}

static void draw_version(void)
{
    static const char title[] = "Second Swirl";
    int n = (int)strlen(s_version);
    bool big = n <= 10;
    memset(s_fb, 0, sizeof(s_fb));
    text((RX_SCREEN_W - ((int)sizeof(title) - 1) * 6) / 2, 1, title, false);
    text((RX_SCREEN_W - n * (big ? 12 : 6)) / 2, 4, s_version, big);
}

void rx_screen_task(const uint8_t *vmu192_or_null, const vmu_store_status_t *st, uint32_t now_ms)
{
    rx_screen_view_t v;
    v.vmu = vmu192_or_null;
    v.pad = rx_screen_pad_state();
    v.sd = rx_screen_sd_state(st, now_ms);
    v.bank = st->bank;
    v.switching = st->switching;
    v.next_bank = st->next_bank;
    v.blink_on = ((now_ms / RX_SCREEN_BLINK_MS) & 1u) == 0;
    v.pad_battery = s_pad_battery;
    v.banks_known = st->banks_known;
    v.banks_used = st->banks_used;
    v.notice = st->notice;
    rx_screen_render(&v, s_fb);
    s_last_view = v;
    if (s_version && !s_version_timing)
    {
        s_version_timing = true;
        s_version_from = now_ms;
    }
    if (s_version && (uint32_t)(now_ms - s_version_from) >= RX_SCREEN_VERSION_MS)
        s_version = NULL;
    if (s_version)
        draw_version();
#if RX_DISPLAY_ST7789
    return;                     /* the view is still built (the Dreamwave link sends it); no OLED to drive */
#endif

    /* No answer from the OLED: leave it alone, and try to start it again now and then. It may be a loose wire, or a receiver
     * with no screen, for which this is one quick question every 3 seconds. */
    static uint32_t tried_ms;
    if (!oled_ready())
    {
        if ((uint32_t)(now_ms - tried_ms) < RX_SCREEN_RETRY_MS)
            return;
        tried_ms = now_ms;
        s_page_valid = 0;
        if (!oled_init())
            return;
    }

    unsigned sent = 0, start = s_next_page;
    for (unsigned n = 0; n < RX_SCREEN_PAGES && sent < RX_SCREEN_PAGES_PER_CALL; n++)
    {
        unsigned p = (start + n) % RX_SCREEN_PAGES;
        const uint8_t *want = s_fb + p * RX_SCREEN_W;
        uint8_t *have = s_panel + p * RX_SCREEN_W;
        unsigned x0 = 0, x1 = RX_SCREEN_W - 1;
        if (s_page_valid & (1u << p))
        {
            while (x0 < RX_SCREEN_W && want[x0] == have[x0]) x0++;
            if (x0 == RX_SCREEN_W)
                continue;
            while (x1 > x0 && want[x1] == have[x1]) x1--;
        }
        if (!oled_write_span((uint8_t)p, (uint8_t)x0, want + x0, (uint8_t)(x1 - x0 + 1)))
        {
            tried_ms = now_ms;
            return;
        }
        memcpy(have + x0, want + x0, (size_t)(x1 - x0 + 1));
        s_page_valid |= (uint8_t)(1u << p);
        sent++;
        s_next_page = (uint8_t)((p + 1) % RX_SCREEN_PAGES);    /* next call starts after the last page sent: no starvation */
    }
}
