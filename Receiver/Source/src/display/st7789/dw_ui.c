/**
 * dw_ui.c
 *
 * Dreamwave TFT user interface. See dw_ui.h. Layout is the 1x version of the Design mockup:
 *
 *   y   0..24   status bar      Bluetooth state, battery
 *   y  24..58   game title      "NOW PLAYING", title, game ID
 *   y  58..80   bank row        bank number, 10 pips
 *   y  82..182  middle          VMU screen at 3x (left); Maple slots and receiver link (right)
 *   y 184..240  SD panel        card status, save progress, "safe to power off"
 *
 * How it works. The screen is a table of widgets (WIDGETS... near the end): a rectangle, a function that draws it, and a
 * function that makes a "signature", a number worked out from every value the widget shows. dw_ui_task() goes through the
 * table; a widget whose signature is the same as when it was last drawn is skipped, and the others are drawn into a buffer
 * and sent. So if you make a widget show a new value, add that value to its sig_ function too, or it won't be redrawn.
 *
 * There are four tables: main screen and controller view, each landscape and portrait. The draw functions are shared between
 * the two orientations and take the positions that differ from a layout struct (LL, PL).
 */

#include <stdio.h>
#include <string.h>

#include "dw_ui.h"
#include "gfx.h"
#include "font_data.h"

/* ---------------------------------------------------------------- palette */
#define C_BG        GFX_HEX(0x0B1018)
#define C_PANEL     GFX_HEX(0x101826)
#define C_LINE      GFX_HEX(0x1E2A3C)
#define C_TEXT      GFX_HEX(0xEAF0F8)
#define C_MUTED     GFX_HEX(0x93A4BC)
#define C_DIM       GFX_HEX(0x3A4A63)
#define C_ACCENT    GFX_HEX(0xFF8A2A)
#define C_RING      GFX_HEX(0xFFE3C2)
#define C_OK        GFX_HEX(0x5BD68A)
#define C_WARN      GFX_HEX(0xFFC24A)
#define C_BAD       GFX_HEX(0xFF7A7A)
#define C_OK_BG     GFX_HEX(0x12301F)
#define C_WARN_BG   GFX_HEX(0x3A2C0C)
#define C_BAD_BG    GFX_HEX(0x3A1414)
#define C_LCD_BG    GFX_HEX(0xB7C79B)
#define C_LCD_INK   GFX_HEX(0x1E2A1B)

/* Short names for the fonts: small labels, normal and bold text, the title, and fixed-width digits */
#define F_LABEL   (&gfx_font_label)
#define F_TEXT    (&gfx_font_text)
#define F_TEXT_B  (&gfx_font_text_b)
#define F_TITLE   (&gfx_font_title)
#define F_MONO    (&gfx_font_mono)
#define F_MONO_B  (&gfx_font_mono_b)

/* Two characters the fonts keep at codes 1 and 2 */
#define MIDDOT "\001"
#define ARROW  "\002"

/* ---------------------------------------------------------------- view model */

/* The state plus values derived from time, so blinking and "saved Ns ago" take part in change detection. */
typedef struct {
    const dw_ui_state_t *s;
    bool     bt_lit;
    int32_t  saved_ago_s;       /* -1 unknown */
} view_t;

/* ---------------------------------------------------------------- layout (landscape 320x240, or portrait 240x320) */

/* Where the widgets that move between the two layouts sit. Set by dw_ui_task() before drawing (one UI per firmware). */
typedef struct {
    int  w;                         /* screen width */
    int  maple_x, maple_x1, maple_y, row0, row_dy;   /* Maple box: left, right edge, top, first row, row pitch */
    int  link_x, link_x1, link_y;   /* link box */
    int  sd_y;                      /* top of the SD panel */
    bool compact;                   /* short words where the portrait boxes are narrow */
} layout_t;

static const layout_t LAYOUT_LANDSCAPE = { 320, 160, 312, 82, 13, 15, 160, 312, 142, 184, false };
static const layout_t LAYOUT_PORTRAIT  = { 240,   8, 128, 212, 12, 14, 134, 232, 212, 265, true  };
static layout_t LL;

/* ---------------------------------------------------------------- small helpers */

/* Capitals, cut to fit */
static void upper(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    for (; src[i] && i + 1 < cap; i++)
        dst[i] = (src[i] >= 'a' && src[i] <= 'z') ? (char)(src[i] - 32) : src[i];
    dst[i] = '\0';
}

/* Draw a caps label (letter-spaced) and return the x after it */
static int caps_label(gfx_t *g, int x, int baseline, const char *s, gfx_color_t c)
{
    char buf[40];
    upper(buf, sizeof(buf), s);
    return gfx_text(g, F_LABEL, x, baseline, buf, c, 1);
}

/* The width caps_label() would take */
static int caps_width(const gfx_font_t *f, const char *s, int spacing)
{
    char buf[48];
    upper(buf, sizeof(buf), s);
    return gfx_text_width(f, buf, spacing);
}

/* "saved 12s ago", then minutes, then hours */
static void fmt_ago(char *out, size_t n, int32_t s)
{
    if (s < 60)        snprintf(out, n, "saved %lds ago", (long)s);
    else if (s < 3600) snprintf(out, n, "saved %ldm ago", (long)(s / 60));
    else               snprintf(out, n, "saved %ldh ago", (long)(s / 3600));
}

/* The Bluetooth sign: a line through six points in a 14x24 box, scaled and placed */
static void draw_rune(gfx_t *g, float ox, float oy, float s, gfx_color_t c)
{
    static const float p[] = { 1, 7, 12, 17, 7, 22, 7, 2, 12, 7, 1, 17 };
    float q[12];
    for (int i = 0; i < 12; i += 2) { q[i] = ox + p[i] * s; q[i + 1] = oy + p[i + 1] * s; }
    gfx_polyline(g, q, 6, 1.5f, c, false);
}

/* Quadratic curve as a polyline */
static void draw_quad(gfx_t *g, float x0, float y0, float cx, float cy, float x1, float y1, float w, gfx_color_t c)
{
    float pts[2 * 7];
    for (int i = 0; i < 7; i++)
    {
        float t = i / 6.0f, u = 1.0f - t;
        pts[2 * i]     = u * u * x0 + 2 * u * t * cx + t * t * x1;
        pts[2 * i + 1] = u * u * y0 + 2 * u * t * cy + t * t * y1;
    }
    gfx_polyline(g, pts, 7, w, c, false);
}

/* ---------------------------------------------------------------- widgets */

/* ---- status bar (0,0,320,24) ---- */
static void draw_status(gfx_t *g, const view_t *v)
{
    const ui_status_t *st = &v->s->status;
    gfx_fill_rect(g, 0, 23, LL.w, 1, C_LINE);

    /* Bluetooth icon: 14x24 design box at 0.58 scale */
    const float s = 0.58f;
    gfx_color_t ic = (st->bt == UI_BT_DISCONNECTED) ? C_MUTED : C_ACCENT;
    if (v->bt_lit)
    {
        draw_rune(g, 10.0f, 5.0f, s, ic);
        if (st->bt == UI_BT_PAIRING)
        {
            draw_quad(g, 10 + 15 * s, 5 + 9 * s, 10 + 18 * s, 5 + 12 * s, 10 + 15 * s, 5 + 15 * s, 1.3f, ic);
            draw_quad(g, 10 + 18 * s, 5 + 6 * s, 10 + 23 * s, 5 + 12 * s, 10 + 18 * s, 5 + 18 * s, 1.3f, ic);
        }
    }
    if (st->bt == UI_BT_DISCONNECTED)
        gfx_line(g, 7.0f, 19.0f, 20.0f, 4.5f, 1.5f, C_MUTED);      /* strike-through */

    const char *name;
    char detail[24] = "";
    switch (st->bt)
    {
        case UI_BT_CONNECTED:    name = "CONNECTED";    snprintf(detail, sizeof(detail), "%s", st->host); break;
        case UI_BT_PAIRING:      name = "PAIRING";      snprintf(detail, sizeof(detail), "discoverable"); break;
        case UI_BT_RECONNECTING: name = "RECONNECTING";
            if (st->reconnect_attempt) snprintf(detail, sizeof(detail), "attempt %u/3", st->reconnect_attempt);
            break;
        default:                 name = "DISCONNECTED"; break;
    }
    if (st->detail[0])
        snprintf(detail, sizeof(detail), "%s", st->detail);
    if (st->name[0])
        name = st->name;
    /* Battery, right-aligned: [LOW] [bolt] [battery] NN% */
    char pct[8];
    if (st->battery_known) snprintf(pct, sizeof(pct), "%u%%", st->battery_pct);
    else                   snprintf(pct, sizeof(pct), "--%%");
    bool low = st->battery_known && st->battery_pct < 20;
    gfx_color_t bc = !st->battery_known ? C_MUTED : (low ? C_BAD : C_TEXT);
    int tw = gfx_text_width(F_MONO_B, pct, 0);
    int tx = LL.w - 8 - tw;
    gfx_text(g, F_MONO_B, tx, 17, pct, bc, 0);

    int bx = tx - 6 - 22;                          /* battery body 21x11 + nub */
    gfx_round_rect(g, (float)bx, 6.0f, 21.0f, 11.0f, 2.0f, false, 0, 1.2f, C_TEXT);
    gfx_fill_rect(g, bx + 21, 9, 2, 5, C_TEXT);
    if (st->battery_known)
    {
        int fw = (st->battery_pct * 17 + 50) / 100;
        if (fw < 1 && st->battery_pct > 0) fw = 1;
        gfx_color_t fc = low ? C_BAD : (st->battery_pct < 35 ? C_WARN : C_OK);
        if (fw > 0)
            gfx_fill_rect(g, bx + 2, 8, fw, 7, fc);
    }
    int lx = bx - 4;
    int cluster_left = bx;
    if (st->charging)
    {
        static const float bolt[] = { 4, 0.5f, 0, 8, 3, 8, 2, 14.5f, 6.5f, 6, 3.5f, 6 };
        float q[12];
        for (int i = 0; i < 12; i += 2) { q[i] = (float)(lx - 8) + bolt[i]; q[i + 1] = 5.0f + bolt[i + 1]; }
        gfx_polyline(g, q, 6, 1.2f, C_WARN, true);
        lx -= 12;
        cluster_left = lx + 4;
    }
    if (low)
    {
        int w = caps_width(F_LABEL, "low", 1);
        caps_label(g, lx - w, 16, "low", C_BAD);
        cluster_left = lx - w;
    }

    /* Left side last, so the detail text can use exactly the space the battery cluster leaves */
    int x = gfx_text(g, F_TEXT_B, 29, 17, name, C_TEXT, 1);
    if (detail[0])
        gfx_text_fit(g, F_LABEL, x + 6, 17, detail, C_MUTED, 0, cluster_left - 8 - (x + 6));
}

/* ---- game title (0,24,320,34) ---- */
static void draw_title(gfx_t *g, const view_t *v)
{
    const ui_game_t *gm = &v->s->game;
    caps_label(g, 8, 24 + 11, "Now playing", C_MUTED);

    int chip_w = 0;
    if (gm->valid && gm->game_id[0])
    {
        chip_w = gfx_text_width(F_MONO, gm->game_id, 0) + 10;
        /* portrait: the ID goes up beside "NOW PLAYING", so the title gets the whole width */
        float cx = (float)(LL.w - 8) - chip_w, cy = LL.compact ? 24 + 2.0f : 24 + 17.0f;
        gfx_round_rect(g, cx, cy, (float)chip_w, LL.compact ? 13.0f : 15.0f, 3.0f, false, 0, 1.0f, C_LINE);
        gfx_text(g, F_MONO, (int)cx + 5, (int)cy + (LL.compact ? 10 : 11), gm->game_id, C_MUTED, 0);
        if (LL.compact)
            chip_w = 0;
    }

    const char *t;
    gfx_color_t tc = C_TEXT;
    if (!gm->valid)            { t = "Waiting for receiver"; tc = C_MUTED; }
    else if (!gm->title_known) { t = "Unknown game"; }
    else                       { t = gm->title; }
    gfx_text_fit(g, F_TITLE, 8, 24 + 29, t, tc, 0, LL.w - 16 - (chip_w ? chip_w + 8 : 0));
}

/* ---- bank row (0,58,320,22) ---- */
static void draw_bank(gfx_t *g, const view_t *v)
{
    const ui_game_t *gm = &v->s->game;
    const int y0 = 58;
    gfx_fill_rect(g, 0, 79, LL.w, 1, C_LINE);

    int x = caps_label(g, 8, y0 + 14, "Bank", C_MUTED) + 6;
    char num[16];
    if (!gm->valid)          snprintf(num, sizeof(num), "--");
    else if (gm->switching)  snprintf(num, sizeof(num), "%u " ARROW " %u", gm->bank, gm->next_bank);   /* 0-9, as the receiver and its files */
    else                     snprintf(num, sizeof(num), "%u", gm->bank);
    x = gfx_text(g, F_MONO_B, x, y0 + 15, num, C_TEXT, 0) + 8;

    unsigned active = gm->switching ? gm->next_bank : gm->bank;
    const float cy = y0 + 11.0f;
    for (unsigned i = 0; i < DW_UI_BANKS; i++)
    {
        bool used = gm->valid && (gm->banks_used & (1u << i));
        bool is_active = gm->valid && i == active;
        if (is_active && used)
        {
            gfx_round_rect(g, (float)x, cy - 5, 10, 10, 2.0f, true, C_RING, 1.5f, C_ACCENT);
        }
        else if (is_active)
        {
            gfx_fill_rect(g, x, (int)cy - 5, 10, 10, C_BG);
            gfx_dashed_rect(g, x, (int)cy - 5, 10, 10, 2, C_ACCENT);
        }
        else if (used)
        {
            gfx_round_rect(g, (float)x, cy - 3, 10, 6, 1.5f, true, C_ACCENT, 0, 0);
        }
        else
        {
            gfx_round_rect(g, (float)x, cy - 3, 10, 6, 1.5f, false, 0, 1.0f, C_DIM);
        }
        x += 13;
    }

    if (gm->valid && !(gm->banks_used & (1u << active)) && x + 3 + caps_width(F_LABEL, "empty", 1) <= LL.w)   /* (upright: not during a switch) */
        caps_label(g, x + 3, y0 + 14, "empty", C_TEXT);
}

/* ---- VMU screen (7,83,146,98) ---- */
static void draw_vmu(gfx_t *g, const view_t *v)
{
    const ui_vmu_t *vm = &v->s->vmu;
    gfx_round_rect(g, 7.0f, 83.0f, 146.0f, 98.0f, 1.0f, false, 0, 1.0f, GFX_HEX(0x2A3446));
    static const uint8_t blank[DW_UI_VMU_BYTES] = { 0 };
    gfx_blit_1bpp(g, 8, 84, vm->valid ? vm->bits : blank, 48, 32, 3, C_LCD_INK, C_LCD_BG);
}

/* ---- portrait: VMU screen at 4x (23,82,194,130), drawn in two halves ---- */
static void draw_vmu_p(gfx_t *g, const view_t *v)
{
    const ui_vmu_t *vm = &v->s->vmu;
    gfx_round_rect(g, 23.0f, 82.0f, 194.0f, 130.0f, 1.0f, false, 0, 1.0f, GFX_HEX(0x2A3446));
    static const uint8_t blank[DW_UI_VMU_BYTES] = { 0 };
    gfx_blit_1bpp(g, 24, 83, vm->valid ? vm->bits : blank, 48, 32, 4, C_LCD_INK, C_LCD_BG);
}

/* ---- Maple slots (160,82,152,58) ---- */
static void draw_dev_row(gfx_t *g, int y, ui_dev_t kind, bool is_main)
{
    char glyph[2] = { '-', 0 };
    const char *name = "Empty";
    const char *status = NULL;
    gfx_color_t status_c = C_OK, box = C_DIM, text = C_MUTED;

    switch (kind)
    {
        case UI_DEV_CONTROLLER: glyph[0] = 'C'; name = "Controller"; status = "OK"; box = C_ACCENT; text = C_TEXT; break;
        case UI_DEV_VMU:        glyph[0] = 'V'; name = "VMU";        status = "OK"; box = C_ACCENT; text = C_TEXT; break;
        case UI_DEV_RUMBLE:     glyph[0] = 'R'; name = "Rumble pak"; status = "OK"; box = C_ACCENT; text = C_TEXT; break;
        case UI_DEV_SEARCHING:  name = is_main ? "Controller" : "VMU"; status = LL.compact ? "wait" : "searching"; status_c = C_WARN; break;
        default: break;
    }
    const int x0 = LL.maple_x;
    gfx_round_rect(g, (float)x0, (float)y, 13.0f, 13.0f, 2.0f, false, 0, 1.0f, box);
    int gw = gfx_text_width(F_MONO, glyph, 0);
    gfx_text(g, F_MONO, x0 + (13 - gw) / 2, y + 10, glyph, box == C_DIM ? C_MUTED : C_ACCENT, 0);
    gfx_text(g, F_TEXT, x0 + 19, y + 11, name, text, 0);
    if (status)
    {
        const gfx_font_t *f = (status[0] == 'O') ? F_MONO : F_LABEL;
        int w = gfx_text_width(f, status, 0);
        gfx_text(g, f, LL.maple_x1 - w, y + 10, status, status_c, 0);
    }
}

static void draw_maple(gfx_t *g, const view_t *v)
{
    const ui_maple_t *m = &v->s->maple;
    caps_label(g, LL.maple_x, LL.maple_y + 9, "Maple bus", C_MUTED);
    draw_dev_row(g, LL.maple_y + LL.row0, m->main_dev, true);
    draw_dev_row(g, LL.maple_y + LL.row0 + LL.row_dy, m->slot1, false);
    draw_dev_row(g, LL.maple_y + LL.row0 + 2 * LL.row_dy, m->slot2, false);
}

/* ---- receiver link (160,142,152,40) ---- */
static void draw_link(gfx_t *g, const view_t *v)
{
    const ui_link_t *l = &v->s->link;
    char a[12], b[12];
    if (l->latency_ms >= 0)    snprintf(a, sizeof(a), "%d ms", l->latency_ms);   else snprintf(a, sizeof(a), "-- ms");
    if (l->reports_per_s >= 0) snprintf(b, sizeof(b), "%d/s", l->reports_per_s); else snprintf(b, sizeof(b), "--/s");
    gfx_color_t nc1 = l->latency_ms >= 0 ? C_TEXT : C_MUTED, nc2 = l->reports_per_s >= 0 ? C_TEXT : C_MUTED;

    const int x0 = LL.link_x, y0 = LL.link_y;
    caps_label(g, x0, y0 + 9, l->label[0] ? l->label : "Receiver link", C_MUTED);
    int x = gfx_text(g, F_MONO_B, x0, y0 + 24, a, nc1, 0);
    gfx_text(g, F_LABEL, x + 5, y0 + 24, "latency", C_MUTED, 0);
    x = gfx_text(g, F_MONO_B, x0, y0 + 37, b, nc2, 0);
    gfx_text(g, F_LABEL, x + 5, y0 + 37, "reports", C_MUTED, 0);
    if (l->show_pad_battery)
    {
        /* the controller's battery: a small gauge and the number. Portrait: a third row, "pad" after it;
         * landscape: no room below, so a little column at the right, "controller" over it. */
        int p = l->pad_battery_pct;
        bool known = p >= 0, low = known && p < 20;
        gfx_color_t fc = low ? C_BAD : (p < 35 ? C_WARN : C_OK);
        gfx_color_t ic = known ? C_TEXT : C_MUTED;
        char c[8];
        if (known) snprintf(c, sizeof(c), "%d%%", p); else snprintf(c, sizeof(c), "--%%");
        int base, bx;
        if (LL.compact)
        {
            base = y0 + 50;
            bx = x0;
        }
        else
        {
            base = y0 + 37;
            int w = 21 + gfx_text_width(F_MONO_B, c, 0);
            bx = LL.link_x1 - w;
            int lw = gfx_text_width(F_LABEL, "controller", 0);
            gfx_text(g, F_LABEL, LL.link_x1 - lw, y0 + 24, "controller", C_MUTED, 0);
        }
        const int by = base - 9;
        gfx_round_rect(g, (float)bx, (float)by, 15.0f, 9.0f, 1.5f, false, 0, 1.1f, ic);
        gfx_fill_rect(g, bx + 15, by + 3, 2, 3, ic);
        if (known)
        {
            int fw = (p * 11 + 50) / 100;
            if (fw < 1 && p > 0) fw = 1;
            if (fw > 0) gfx_fill_rect(g, bx + 2, by + 2, fw, 5, fc);
        }
        x = gfx_text(g, F_MONO_B, bx + 21, base, c, known ? (low ? C_BAD : C_TEXT) : C_MUTED, 0);
        if (LL.compact)
            gfx_text(g, F_LABEL, x + 5, base, "pad", C_MUTED, 0);      /* "controller" doesn't fit the narrow box */
    }
}


/* ---------------------------------------------------------------- controller view (the mirror: its o button) */

/* What the receiver is sending the Dreamcast right now: triggers, the stick (and the second stick, for dual-analog
 * modes), the d-pad, A B X Y, C and Z, Start, and the pad's battery. Each group is its own widget, so a moving stick
 * only redraws the stick. */
typedef struct {
    int   title_base, trig_y, trig_h, lbar0, lbar1, rbar0, rbar1;
    float st_cx, st_cy, st_r;           /* the stick */
    float s2_cx, s2_cy, s2_r;           /* the second stick */
    float dp_cx, dp_cy;                 /* d-pad centre */
    float bt_cx, bt_cy;                 /* A B X Y centre */
    float cz_y;                         /* C and Z row */
    float start_cx, start_cy;
    int   read_x, read_base;            /* the numbers */
} pad_layout_t;

static const pad_layout_t PAD_PORTRAIT  = { 42, 56, 12, 22, 112, 128, 218,  64, 121, 38,  178, 234, 25,
                                            64, 220,  178, 118, 176,  118, 198,   8, 296 };
static const pad_layout_t PAD_LANDSCAPE = { 40, 50, 10, 22, 150, 170, 298,  70, 110, 36,  160,  94, 25,
                                            70, 190,  250, 110, 172,  160, 172, 118, 234 };
/* The controller view's layout in use, as LL is the main screen's */
static pad_layout_t PL;

/* A round button with its letter, filled while held */
static void pad_button(gfx_t *g, float cx, float cy, float r, const char *label, bool held)
{
    if (held)
        gfx_round_rect(g, cx - r, cy - r, 2 * r, 2 * r, r, true, C_ACCENT, 1.2f, C_ACCENT);
    else
        gfx_round_rect(g, cx - r, cy - r, 2 * r, 2 * r, r, false, 0, 1.2f, C_DIM);
    int w = gfx_text_width(F_TEXT_B, label, 0);
    gfx_text(g, F_TEXT_B, (int)(cx - w / 2.0f + 0.5f), (int)(cy + 5), label, held ? C_BG : C_MUTED, 0);
}

/* A stick: a circle with a cross, and a dot where it is pushed. The dot turns orange outside a small dead zone. */
static void pad_stick(gfx_t *g, float cx, float cy, float r, uint8_t x, uint8_t y, bool valid, const char *label)
{
    gfx_round_rect(g, cx - r, cy - r, 2 * r, 2 * r, r, false, 0, 1.2f, C_DIM);
    gfx_line(g, cx - r + 4, cy, cx + r - 4, cy, 1.0f, C_LINE);
    gfx_line(g, cx, cy - r + 4, cx, cy + r - 4, 1.0f, C_LINE);
    gfx_fill_rect(g, (int)cx - 1, (int)cy - 1, 3, 3, C_MUTED);
    if (valid)
    {
        float k = (r - 7) / 128.0f;
        float px = cx + ((int)x - 128) * k, py = cy + ((int)y - 128) * k;
        bool moved = x < 118 || x > 138 || y < 118 || y > 138;
        gfx_round_rect(g, px - 6, py - 6, 12, 12, 6, true, moved ? C_ACCENT : C_TEXT, 1.0f, moved ? C_ACCENT : C_TEXT);
    }
    if (label)
    {
        int w = caps_width(F_LABEL, label, 1);
        caps_label(g, (int)(cx - w / 2.0f), (int)(cy + r + 13), label, C_MUTED);
    }
}

/* title row: "CONTROLLER", and the pad's battery (or "waiting for the receiver") */
static void draw_pad_title(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    caps_label(g, 8, PL.title_base, "Controller", C_MUTED);
    if (!p->valid)
    {
        const char *t = "waiting for the receiver";
        int w = gfx_text_width(F_LABEL, t, 0);
        gfx_text(g, F_LABEL, LL.w - 8 - w, PL.title_base, t, C_MUTED, 0);
        return;
    }
    int pct = v->s->link.pad_battery_pct;
    bool known = pct >= 0, low = known && pct < 20;
    char c[8];
    if (known) snprintf(c, sizeof(c), "%d%%", pct); else snprintf(c, sizeof(c), "--%%");
    int tw = gfx_text_width(F_MONO_B, c, 0);
    int tx = LL.w - 8 - tw;
    gfx_text(g, F_MONO_B, tx, PL.title_base, c, known ? (low ? C_BAD : C_TEXT) : C_MUTED, 0);
    int bx = tx - 21, by = PL.title_base - 9;
    gfx_color_t ic = known ? C_TEXT : C_MUTED;
    gfx_round_rect(g, (float)bx, (float)by, 15.0f, 9.0f, 1.5f, false, 0, 1.1f, ic);
    gfx_fill_rect(g, bx + 15, by + 3, 2, 3, ic);
    if (known)
    {
        int fw = (pct * 11 + 50) / 100;
        if (fw < 1 && pct > 0) fw = 1;
        if (fw > 0) gfx_fill_rect(g, bx + 2, by + 2, fw, 5, low ? C_BAD : (pct < 35 ? C_WARN : C_OK));
    }
    int lw = caps_width(F_LABEL, "Battery", 1);
    caps_label(g, bx - 6 - lw, PL.title_base, "Battery", C_MUTED);
}

/* A trigger as a bar, filled as far as it is pulled */
static void pad_trigger(gfx_t *g, int x0, int x1, uint8_t val, bool valid)
{
    float w = (float)(x1 - x0);
    gfx_round_rect(g, (float)x0, (float)PL.trig_y, w, (float)PL.trig_h, 3.0f, false, 0, 1.0f, C_DIM);
    int fw = valid ? (int)((w - 4) * val / 255.0f + 0.5f) : 0;
    if (fw > 0)
        gfx_fill_rect(g, x0 + 2, PL.trig_y + 2, fw, PL.trig_h - 4, C_ACCENT);
}

static void draw_pad_triggers(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    int base = PL.trig_y + PL.trig_h - 1;
    gfx_text(g, F_TEXT_B, 8, base, "L", C_MUTED, 0);
    pad_trigger(g, PL.lbar0, PL.lbar1, p->lt, p->valid);
    pad_trigger(g, PL.rbar0, PL.rbar1, p->rt, p->valid);
    gfx_text(g, F_TEXT_B, PL.rbar1 + 5, base, "R", C_MUTED, 0);
}

static void draw_pad_stick(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    pad_stick(g, PL.st_cx, PL.st_cy, PL.st_r, p->jx, p->jy, p->valid, NULL);
}

static void draw_pad_stick2(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    pad_stick(g, PL.s2_cx, PL.s2_cy, PL.s2_r, p->j2x, p->j2y, p->valid, "2nd stick");
}

static void draw_pad_buttons(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    uint16_t h = p->valid ? p->held : 0;
    const float d = 26.0f, r = 12.0f;
    pad_button(g, PL.bt_cx, PL.bt_cy - d, r, "Y", h & UI_PAD_Y);
    pad_button(g, PL.bt_cx - d, PL.bt_cy, r, "X", h & UI_PAD_X);
    pad_button(g, PL.bt_cx + d, PL.bt_cy, r, "B", h & UI_PAD_B);
    pad_button(g, PL.bt_cx, PL.bt_cy + d, r, "A", h & UI_PAD_A);
    pad_button(g, PL.bt_cx - 16, PL.cz_y, 10.0f, "C", h & UI_PAD_C);
    pad_button(g, PL.bt_cx + 16, PL.cz_y, 10.0f, "Z", h & UI_PAD_Z);
}

/* The d-pad and START */
static void draw_pad_dpad(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    uint16_t h = p->valid ? p->held : 0;
    const float a = 15.0f, s = 7.0f;            /* arm offset, half a square */
    const struct { float dx, dy; uint16_t bit; } arms[] = {
        { 0, -a, UI_PAD_UP }, { 0, a, UI_PAD_DOWN }, { -a, 0, UI_PAD_LEFT }, { a, 0, UI_PAD_RIGHT } };
    for (unsigned i = 0; i < 4; i++)
    {
        float x = PL.dp_cx + arms[i].dx - s, y = PL.dp_cy + arms[i].dy - s;
        bool held = h & arms[i].bit;
        gfx_round_rect(g, x, y, 2 * s, 2 * s, 2.5f, held, C_ACCENT, 1.2f, held ? C_ACCENT : C_DIM);
    }
    gfx_round_rect(g, PL.dp_cx - s, PL.dp_cy - s, 2 * s, 2 * s, 1.0f, false, 0, 1.0f, C_LINE);
    bool st = h & UI_PAD_START;
    gfx_round_rect(g, PL.start_cx - 17, PL.start_cy - 6, 34.0f, 12.0f, 6.0f, st, C_ACCENT, 1.2f, st ? C_ACCENT : C_DIM);
    int w = caps_width(F_LABEL, "Start", 1);
    caps_label(g, (int)(PL.start_cx - w / 2.0f), (int)PL.start_cy + 20, "Start", C_MUTED);
}

/* The raw numbers, for checking a stick's centre and range */
static void draw_pad_numbers(gfx_t *g, const view_t *v)
{
    const ui_pad_t *p = &v->s->pad;
    char t[48];
    if (p->valid)
        snprintf(t, sizeof(t), "X %3u  Y %3u   L %3u  R %3u", p->jx, p->jy, p->lt, p->rt);
    else
        snprintf(t, sizeof(t), "X  --  Y  --   L  --  R  --");
    gfx_text(g, F_MONO, PL.read_x, PL.read_base, t, C_MUTED, 0);
}

/* defined with the other signatures below */
static uint32_t sig_pad_title(const view_t *v);
static uint32_t sig_pad_triggers(const view_t *v);
static uint32_t sig_pad_stick(const view_t *v);
static uint32_t sig_pad_stick2(const view_t *v);
static uint32_t sig_pad_buttons(const view_t *v);
static uint32_t sig_pad_numbers(const view_t *v);

/* ---- SD panel: three rows ---- */
/* A card with its corner cut off */
static void draw_sd_icon(gfx_t *g, float x, float y, gfx_color_t c)
{
    static const float p[] = { 0, 0, 6, 0, 9, 3, 9, 11, 0, 11 };
    float q[10];
    for (int i = 0; i < 10; i += 2) { q[i] = x + p[i]; q[i + 1] = y + p[i + 1]; }
    gfx_polyline(g, q, 5, 1.2f, c, true);
    for (int i = 0; i < 3; i++)
        gfx_fill_rect(g, (int)x + 2 + i * 2, (int)y + 2, 1, 3, c);
}

/* The R and W boxes, lit while the card is read or written */
static void draw_chip(gfx_t *g, int x, int y, const char *letter, bool lit)
{
    gfx_color_t edge = lit ? C_WARN : C_DIM;
    gfx_round_rect(g, (float)x, (float)y, 15.0f, 15.0f, 3.0f, lit, C_WARN, 1.0f, edge);
    int w = gfx_text_width(F_MONO, letter, 0);
    gfx_text(g, F_MONO, x + (15 - w) / 2, y + 11, letter, lit ? C_BG : C_MUTED, 0);
}

/* row 1 (0,184,320,19): the card's state */
static void draw_sd1(gfx_t *g, const view_t *v)
{
    const ui_sd_t *sd = &v->s->sd;
    const int Y = LL.sd_y;
    gfx_fill_rect(g, 0, Y, LL.w, 1, C_LINE);
    draw_sd_icon(g, 8.0f, (float)(Y + 5), C_TEXT);
    char name[8];
    upper(name, sizeof(name), "SD card");
    int x = gfx_text(g, F_TEXT_B, 24, Y + 14, name, C_TEXT, 1) + 8;

    char buf[40];
    gfx_color_t c = C_MUTED;
    switch (sd->card)
    {
        case UI_SD_OK:
            if (sd->free_mb == 0)
                snprintf(buf, sizeof(buf), "card ready");          /* free space not reported */
            else if (sd->free_mb >= 1024)
                snprintf(buf, sizeof(buf), "FAT32 " MIDDOT " %lu.%lu GB free",
                         (unsigned long)((sd->free_mb * 10 + 512) / 1024 / 10),
                         (unsigned long)((sd->free_mb * 10 + 512) / 1024 % 10));
            else
                snprintf(buf, sizeof(buf), "FAT32 " MIDDOT " %lu MB free", (unsigned long)sd->free_mb);
            break;
        case UI_SD_NO_CARD: snprintf(buf, sizeof(buf), LL.compact ? "NO CARD" : "NO CARD DETECTED"); c = C_BAD; break;
        case UI_SD_ERROR:   snprintf(buf, sizeof(buf), "CARD ERROR");       c = C_BAD; break;
        default:            snprintf(buf, sizeof(buf), "waiting for receiver"); break;
    }
    gfx_text_fit(g, (sd->card == UI_SD_NO_CARD || sd->card == UI_SD_ERROR) ? F_TEXT_B : F_TEXT,
                 x, Y + 14, buf, c, 0, LL.w - 40 - x);

    draw_chip(g, LL.w - 39, Y + 3, "R", sd->reading);
    draw_chip(g, LL.w - 23, Y + 3, "W", sd->writing);
}

/* row 2 (0,203,320,17): the bank, a bar, and when it was last saved */
static void draw_sd2(gfx_t *g, const view_t *v)
{
    const ui_sd_t *sd = &v->s->sd;
    const ui_game_t *gm = &v->s->game;
    const int Y = LL.sd_y + 19;
    const int base = Y + 12;

    char left[24], right[24];
    gfx_color_t fill_c = C_OK;
    int pct = 0;
    right[0] = '\0';

    if (sd->card == UI_SD_UNKNOWN || !gm->valid)
    {
        snprintf(left, sizeof(left), "Bank --");
    }
    else if (sd->card != UI_SD_OK)
    {
        snprintf(left, sizeof(left), "Bank %u", gm->bank);
        snprintf(right, sizeof(right), "RAM only");
    }
    else if (sd->save == UI_SAVE_WRITING)
    {
        snprintf(left, sizeof(left), "Saving bank %u", sd->save_bank);
        if (sd->save_pct)
            snprintf(right, sizeof(right), "%u%%", sd->save_pct);
        fill_c = C_WARN;
        pct = sd->save_pct ? sd->save_pct : 100;        /* 0 = progress not reported: a full amber bar */
    }
    else
    {
        snprintf(left, sizeof(left), "Bank %u", gm->bank);
        if (v->saved_ago_s >= 0) { fmt_ago(right, sizeof(right), v->saved_ago_s); pct = 100; }
    }

    int lw = caps_width(F_LABEL, left, 1);
    caps_label(g, 8, base, left, C_MUTED);

    const gfx_font_t *rf = (sd->save == UI_SAVE_WRITING && sd->card == UI_SD_OK) ? F_MONO_B : F_LABEL;
    int rw = right[0] ? gfx_text_width(rf, right, 0) : 0;
    if (right[0])
        gfx_text(g, rf, LL.w - 8 - rw, base, right, (rf == F_MONO_B) ? C_TEXT : C_MUTED, 0);

    int tx0 = 8 + lw + 8, tx1 = LL.w - 8 - rw - 8;
    if (tx1 - tx0 >= 10)
    {
        gfx_round_rect(g, (float)tx0, Y + 5.0f, (float)(tx1 - tx0), 7.0f, 3.5f, true, C_LINE, 0, 0);
        int fw = (tx1 - tx0) * pct / 100;
        if (fw >= 4)
            gfx_round_rect(g, (float)tx0, Y + 5.0f, (float)fw, 7.0f, 3.5f, true, fill_c, 0, 0);
    }
}

/* row 3 (0,220,320,20): the answer to "can I switch the console off?" */
static void draw_sd3(gfx_t *g, const view_t *v)
{
    const ui_sd_t *sd = &v->s->sd;
    const char *text;
    gfx_color_t fg, bg;
    int icon;                                       /* 0 check, 1 warn, 2 x, 3 dash */

    if (sd->card == UI_SD_UNKNOWN)                  { text = "No link to receiver"; fg = C_MUTED; bg = C_BG; icon = 3; }
    else if (sd->card != UI_SD_OK ||
             sd->save == UI_SAVE_NOT_STORED)        { text = "Saves not stored";    fg = C_BAD;  bg = C_BAD_BG;  icon = 2; }
    else if (sd->save == UI_SAVE_WRITING)           { text = LL.compact ? "Writing - wait" : "Writing - do not power off";
                                                      fg = C_WARN; bg = C_WARN_BG; icon = 1; }
    else                                            { text = "Safe to power off";   fg = C_OK;   bg = C_OK_BG;   icon = 0; }

    char buf[40];
    upper(buf, sizeof(buf), text);
    int tw = gfx_text_width(F_TEXT_B, buf, 1);
    int pw = 8 + 11 + 6 + tw + 8;
    const float px = 8.0f, py = (float)(LL.sd_y + 38);
    gfx_round_rect(g, px, py, (float)pw, 16.0f, 8.0f, true, bg, 1.0f, fg);

    const float ix = px + 9.0f, iy = py + 3.5f;     /* 10x9 icon area */
    switch (icon)
    {
        case 0: { float p[] = { ix, iy + 4.5f, ix + 3.5f, iy + 8.0f, ix + 10, iy + 0.5f }; gfx_polyline(g, p, 3, 1.8f, fg, false); break; }
        case 1: { float p[] = { ix + 5, iy, ix + 10, iy + 9, ix, iy + 9 }; gfx_polyline(g, p, 3, 1.4f, fg, true);
                  gfx_line(g, ix + 5, iy + 3.5f, ix + 5, iy + 6.0f, 1.4f, fg); break; }
        case 2: gfx_line(g, ix + 1, iy + 0.5f, ix + 9, iy + 8.5f, 1.8f, fg);
                gfx_line(g, ix + 9, iy + 0.5f, ix + 1, iy + 8.5f, 1.8f, fg); break;
        default: gfx_line(g, ix + 1, iy + 4.5f, ix + 9, iy + 4.5f, 1.8f, fg); break;
    }
    gfx_text(g, F_TEXT_B, (int)px + 8 + 11 + 6, LL.sd_y + 51, buf, fg, 1);
}

/* ---------------------------------------------------------------- change detection */

/* The signatures (see the top of this file). FNV-1a: a simple hash that mixes in one byte at a time. HV() adds a variable to
 * the hash, hstr() a string. */

static uint32_t fnv(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    while (n--) { h ^= *b++; h *= 16777619u; }
    return h;
}
#define H0 2166136261u
#define HV(h, x) ((h) = fnv((h), &(x), sizeof(x)))

static uint32_t hstr(uint32_t h, const char *s) { return fnv(h, s, strlen(s) + 1); }

static uint32_t sig_status(const view_t *v)
{
    const ui_status_t *s = &v->s->status;
    uint32_t h = H0;
    HV(h, s->bt); HV(h, s->reconnect_attempt); HV(h, s->battery_known); HV(h, s->battery_pct); HV(h, s->charging);
    HV(h, v->bt_lit);
    h = hstr(h, s->detail);
    h = hstr(h, s->name);
    return hstr(h, s->host);
}
static uint32_t sig_title(const view_t *v)
{
    const ui_game_t *g = &v->s->game;
    uint32_t h = H0;
    HV(h, g->valid); HV(h, g->title_known);
    h = hstr(h, g->title);
    return hstr(h, g->game_id);
}
static uint32_t sig_bank(const view_t *v)
{
    const ui_game_t *g = &v->s->game;
    uint32_t h = H0;
    HV(h, g->valid); HV(h, g->title_known); HV(h, g->bank); HV(h, g->banks_used); HV(h, g->switching); HV(h, g->next_bank);
    return h;
}
static uint32_t sig_vmu(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->vmu.valid);
    return fnv(h, v->s->vmu.bits, DW_UI_VMU_BYTES);
}
static uint32_t sig_maple(const view_t *v)
{
    const ui_maple_t *m = &v->s->maple;
    uint32_t h = H0;
    HV(h, m->main_dev); HV(h, m->slot1); HV(h, m->slot2);
    return h;
}
static uint32_t sig_link(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->link.latency_ms); HV(h, v->s->link.reports_per_s);
    HV(h, v->s->link.show_pad_battery); HV(h, v->s->link.pad_battery_pct);
    return hstr(h, v->s->link.label);
}
static uint32_t sig_sd1(const view_t *v)
{
    const ui_sd_t *s = &v->s->sd;
    uint32_t h = H0;
    HV(h, s->card); HV(h, s->free_mb); HV(h, s->reading); HV(h, s->writing);
    return h;
}
static uint32_t sig_sd2(const view_t *v)
{
    const ui_sd_t *s = &v->s->sd;
    uint32_t h = H0;
    HV(h, s->card); HV(h, s->save); HV(h, s->save_bank); HV(h, s->save_pct); HV(h, v->saved_ago_s);
    HV(h, v->s->game.valid); HV(h, v->s->game.bank);
    return h;
}
static uint32_t sig_sd3(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->sd.card); HV(h, v->s->sd.save);
    return h;
}


static uint32_t sig_pad_title(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->pad.valid); HV(h, v->s->link.pad_battery_pct);
    return h;
}
static uint32_t sig_pad_triggers(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->pad.valid); HV(h, v->s->pad.lt); HV(h, v->s->pad.rt);
    return h;
}
static uint32_t sig_pad_stick(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->pad.valid); HV(h, v->s->pad.jx); HV(h, v->s->pad.jy);
    return h;
}
static uint32_t sig_pad_stick2(const view_t *v)
{
    uint32_t h = H0;
    HV(h, v->s->pad.valid); HV(h, v->s->pad.j2x); HV(h, v->s->pad.j2y);
    return h;
}
static uint32_t sig_pad_buttons(const view_t *v)
{
    uint32_t h = H0;
    uint16_t b = v->s->pad.held & (UI_PAD_A | UI_PAD_B | UI_PAD_X | UI_PAD_Y | UI_PAD_C | UI_PAD_Z);
    HV(h, v->s->pad.valid); HV(h, b);
    return h;
}
static uint32_t sig_pad_dpad(const view_t *v)
{
    uint32_t h = H0;
    uint16_t b = v->s->pad.held & (UI_PAD_UP | UI_PAD_DOWN | UI_PAD_LEFT | UI_PAD_RIGHT | UI_PAD_START);
    HV(h, v->s->pad.valid); HV(h, b);
    return h;
}
static uint32_t sig_pad_numbers(const view_t *v)
{
    uint32_t h = H0;
    const ui_pad_t *p = &v->s->pad;
    HV(h, p->valid); HV(h, p->jx); HV(h, p->jy); HV(h, p->lt); HV(h, p->rt);
    return h;
}

/* One row of the tables below. No widget may be larger than DW_UI_SCRATCH_PX pixels, or overlap another. */
typedef struct {
    int x, y, w, h;
    gfx_color_t bg;
    void (*draw)(gfx_t *, const view_t *);
    uint32_t (*sig)(const view_t *);
} widget_t;

static const widget_t WIDGETS[] = {
    {   0,   0, 320, 24, C_PANEL, draw_status, sig_status },
    {   0,  24, 320, 34, C_BG,    draw_title,  sig_title  },
    {   0,  58, 320, 22, C_BG,    draw_bank,   sig_bank   },
    {   7,  83, 146, 98, C_BG,    draw_vmu,    sig_vmu    },
    { 160,  82, 152, 58, C_BG,    draw_maple,  sig_maple  },
    { 160, 142, 152, 40, C_BG,    draw_link,   sig_link   },
    {   0, 184, 320, 19, C_PANEL, draw_sd1,    sig_sd1    },
    {   0, 203, 320, 17, C_PANEL, draw_sd2,    sig_sd2    },
    {   0, 220, 320, 20, C_PANEL, draw_sd3,    sig_sd3    },
};

/* Portrait (240x320): the same widgets stacked; the VMU screen at 4x, sent in two halves to fit a scratch buffer.
 *   y   0..24  status    24..58 title    58..80 bank    82..212 VMU    212..265 Maple bus | link    265..320 SD panel */
static const widget_t WIDGETS_P[] = {
    {   0,   0, 240, 24, C_PANEL, draw_status, sig_status },
    {   0,  24, 240, 34, C_BG,    draw_title,  sig_title  },
    {   0,  58, 240, 22, C_BG,    draw_bank,   sig_bank   },
    {  23,  82, 194, 65, C_BG,    draw_vmu_p,  sig_vmu    },
    {  23, 147, 194, 65, C_BG,    draw_vmu_p,  sig_vmu    },
    {   8, 212, 121, 53, C_BG,    draw_maple,  sig_maple  },
    { 134, 212,  98, 53, C_BG,    draw_link,   sig_link   },
    {   0, 265, 240, 19, C_PANEL, draw_sd1,    sig_sd1    },
    {   0, 284, 240, 17, C_PANEL, draw_sd2,    sig_sd2    },
    {   0, 301, 240, 19, C_PANEL, draw_sd3,    sig_sd3    },
};

/* Controller view: the status bar, then the controller, one widget per group */
static const widget_t WIDGETS_C[] = {
    {   0,   0, 320, 24, C_PANEL, draw_status,       sig_status       },
    {   0,  24, 320, 22, C_BG,    draw_pad_title,    sig_pad_title    },
    {   0,  46, 320, 18, C_BG,    draw_pad_triggers, sig_pad_triggers },
    {  26,  66,  88, 88, C_BG,    draw_pad_stick,    sig_pad_stick    },
    { 120,  64,  80, 74, C_BG,    draw_pad_stick2,   sig_pad_stick2   },
    { 200,  66, 100, 120, C_BG,   draw_pad_buttons,  sig_pad_buttons  },
    {  40, 160, 150, 58, C_BG,    draw_pad_dpad,     sig_pad_dpad     },
    { 110, 222, 210, 18, C_BG,    draw_pad_numbers,  sig_pad_numbers  },
};
static const widget_t WIDGETS_CP[] = {
    {   0,   0, 240, 24, C_PANEL, draw_status,       sig_status       },
    {   0,  24, 240, 26, C_BG,    draw_pad_title,    sig_pad_title    },
    {   0,  50, 240, 22, C_BG,    draw_pad_triggers, sig_pad_triggers },
    {  20,  78,  90, 88, C_BG,    draw_pad_stick,    sig_pad_stick    },
    { 126,  78, 106, 110, C_BG,   draw_pad_buttons,  sig_pad_buttons  },
    {  30, 190, 110, 60, C_BG,    draw_pad_dpad,     sig_pad_dpad     },
    { 140, 200,  80, 80, C_BG,    draw_pad_stick2,   sig_pad_stick2   },
    {   0, 282, 240, 22, C_BG,    draw_pad_numbers,  sig_pad_numbers  },
};
_Static_assert(sizeof(WIDGETS_C) / sizeof(WIDGETS_C[0]) <= DW_UI_WIDGETS, "widget table too big");
_Static_assert(sizeof(WIDGETS_CP) / sizeof(WIDGETS_CP[0]) <= DW_UI_WIDGETS, "widget table too big");

_Static_assert(sizeof(WIDGETS) / sizeof(WIDGETS[0]) <= DW_UI_WIDGETS, "widget table too big");
_Static_assert(sizeof(WIDGETS_P) / sizeof(WIDGETS_P[0]) <= DW_UI_WIDGETS, "widget table too big");

/* ---------------------------------------------------------------- public API */

void dw_ui_init(dw_ui_t *ui, const dw_ui_sink_t *sink)
{
    memset(ui, 0, sizeof(*ui));
    ui->sink = *sink;
    ui->state.maple.main_dev = UI_DEV_SEARCHING;
    ui->state.link.latency_ms = -1;
    ui->state.link.reports_per_s = -1;
    ui->state.link.pad_battery_pct = -1;
}

void dw_ui_set_portrait(dw_ui_t *ui, bool portrait)
{
    ui->portrait = portrait;
    dw_ui_invalidate(ui);
}

void dw_ui_set_controller_view(dw_ui_t *ui, bool on)
{
    if (ui->controller_view == on)
        return;
    ui->controller_view = on;
    dw_ui_invalidate(ui);
}

void dw_ui_invalidate(dw_ui_t *ui)
{
    memset(ui->drawn, 0, sizeof(ui->drawn));
    ui->chrome_drawn = false;
}

/* Background for the gaps between the middle-band widgets, sent as strips that fit the scratch buffer */
static void paint_background(dw_ui_t *ui, int x, int y, int w, int h, gfx_color_t c)
{
    int rows = DW_UI_SCRATCH_PX / w;
    for (int yy = y; yy < y + h; yy += rows)
    {
        int hh = (yy + rows <= y + h) ? rows : (y + h - yy);
        uint16_t *buf = ui->sink.acquire(ui->sink.ctx, (size_t)w * hh);
        gfx_t g;
        gfx_begin(&g, buf, x, yy, w, hh, c);
        ui->sink.flush(ui->sink.ctx, x, yy, w, hh, buf);
    }
}

/* One pass: pick the table, fill the gaps between widgets if the view has just changed, then draw what changed */
int dw_ui_task(dw_ui_t *ui, uint32_t now_ms, int max_widgets)
{
    const widget_t *table;
    int n_widgets;
    if (ui->controller_view)
    {
        table = ui->portrait ? WIDGETS_CP : WIDGETS_C;
        n_widgets = ui->portrait ? (int)(sizeof(WIDGETS_CP) / sizeof(WIDGETS_CP[0]))
                                 : (int)(sizeof(WIDGETS_C) / sizeof(WIDGETS_C[0]));
    }
    else
    {
        table = ui->portrait ? WIDGETS_P : WIDGETS;
        n_widgets = ui->portrait ? (int)(sizeof(WIDGETS_P) / sizeof(WIDGETS_P[0]))
                                 : (int)(sizeof(WIDGETS) / sizeof(WIDGETS[0]));
    }
    LL = ui->portrait ? LAYOUT_PORTRAIT : LAYOUT_LANDSCAPE;
    PL = ui->portrait ? PAD_PORTRAIT : PAD_LANDSCAPE;
    if (!ui->chrome_drawn)
    {
        if (ui->controller_view)                    /* everything under the status bar, between the widgets */
            paint_background(ui, 0, 24, LL.w, ui->portrait ? 296 : 216, C_BG);
        else if (ui->portrait)
            paint_background(ui, 0, 80, 240, 185, C_BG);
        else
            paint_background(ui, 0, 80, 320, 104, C_BG);
        ui->chrome_drawn = true;
    }

    view_t v;
    v.s = &ui->state;
    switch (ui->state.status.bt)
    {
        case UI_BT_PAIRING:      v.bt_lit = ((now_ms / 500u) & 1u) == 0; break;
        case UI_BT_RECONNECTING: v.bt_lit = ((now_ms / 200u) & 1u) == 0; break;
        default:                 v.bt_lit = true; break;
    }
    /* the values that change by themselves as time passes */
    v.saved_ago_s = -1;
    /* as a signed difference, so it also works for a save made before this unit was switched on (saved_at_ms has wrapped) */
    int32_t since = (int32_t)(now_ms - ui->state.sd.saved_at_ms);
    if (ui->state.sd.saved_known && since >= 0)
        v.saved_ago_s = since / 1000;

    int done = 0;
    for (int i = 0; i < n_widgets; i++)
    {
        const widget_t *w = &table[i];
        uint32_t sig = w->sig(&v);
        if (ui->drawn[i] && ui->sig[i] == sig)
            continue;
        if (max_widgets > 0 && done >= max_widgets)
            break;                                  /* enough for this pass; the rest next time */

        uint16_t *buf = ui->sink.acquire(ui->sink.ctx, (size_t)w->w * w->h);
        gfx_t g;
        gfx_begin(&g, buf, w->x, w->y, w->w, w->h, w->bg);
        w->draw(&g, &v);
        ui->sink.flush(ui->sink.ctx, w->x, w->y, w->w, w->h, buf);

        ui->sig[i] = sig;
        ui->drawn[i] = true;
        done++;
    }
    return done;
}
