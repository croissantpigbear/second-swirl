/**
 * rx_tft.c: the receiver's ST7789 screen. See rx_tft.h.
 *
 * The game, bank and SD fields are filled exactly as the Dreamwave screen unit fills them from the link
 * (dreamwave dw_tft_local.c), from the same status the receiver sends it (rx_link_build_status), so both screens agree.
 */

#include "display/rx_tft.h"

#if RX_DISPLAY_ST7789

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "display/rx_screen.h"
#include "display/st7789/dw_tft.h"
#include "link/rx_link.h"
#include "link/dw_link_proto.h"
#include "maple/vmu_port.h"
#include "bluetooth/bt.h"

#define VMU_BYTES          192
#define RX_TFT_WIDGETS     1        /* widgets redrawn per call: one rectangle is on the wire while the next is drawn */
#define RX_TFT_CONSOLE_MS  1000     /* the console counts as gone after this long without a Maple frame */

static dw_tft_t s_tft;              /* ~58 KB */
static enum { TFT_OFF, TFT_OK, TFT_FAILED } s_state;

/* Reverse the 8 pixels in a byte */
static uint8_t rev8(uint8_t b)
{
    b = (uint8_t)((b & 0xF0) >> 4 | (b & 0x0F) << 4);
    b = (uint8_t)((b & 0xCC) >> 2 | (b & 0x33) << 2);
    b = (uint8_t)((b & 0xAA) >> 1 | (b & 0x55) << 1);
    return b;
}

/* Set the panel up (about half a second), on the first call */
static bool start(void)
{
    st7789_config_t cfg;
    st7789_config_default(&cfg);        /* the module's settings (landscape, inverted, 15 MHz) ... */
    cfg.spi      = TFT_SPI;             /* ... on the receiver's pins */
    cfg.pin_sck  = PIN_TFT_SCK;
    cfg.pin_mosi = PIN_TFT_MOSI;
    cfg.pin_cs   = PIN_TFT_CS;
    cfg.pin_dc   = PIN_TFT_DC;
    cfg.pin_rst  = PIN_TFT_RST;
    cfg.rotation = RX_TFT_ROTATION;      /* 2/0 portrait (upright box, pins top/bottom), 1/3 landscape; see config.h */
    if (!dw_tft_init(&s_tft, &cfg))
        return false;
    dw_ui_set_portrait(&s_tft.ui, (RX_TFT_ROTATION & 1) == 0);
    return true;
}

/* The controller, in the status bar */
static void fill_status(ui_status_t *s, const rx_screen_view_t *view, uint32_t now_ms)
{
    rx_pad_info_t pad;
    rx_screen_pad_info(&pad);
    uint32_t window = bt_pair_window_left_ms();

    s->detail[0] = s->name[0] = '\0';
    s->reconnect_attempt = 0;
    snprintf(s->host, sizeof(s->host), "%.15s", pad.name[0] ? pad.name : "controller");

    if (window)
    {
        s->bt = UI_BT_PAIRING;          /* GP22 tapped: searching for another controller */
        snprintf(s->detail, sizeof(s->detail), "pair a pad %lus", (unsigned long)((window + 999) / 1000));
    }
    else if (view->pad == RX_PAD_READY)
    {
        s->bt = UI_BT_CONNECTED;
        snprintf(s->detail, sizeof(s->detail), "%s", pad.name[0] ? pad.name : "controller");   /* longer than host */
    }
    else if (view->pad == RX_PAD_LINKING)
    {
        s->bt = UI_BT_RECONNECTING;
        snprintf(s->detail, sizeof(s->detail), "%s", "connecting");
    }
    else if (bt_searching())
    {
        s->bt = UI_BT_PAIRING;
        snprintf(s->detail, sizeof(s->detail), "%s", "searching");
    }
    else
        s->bt = UI_BT_DISCONNECTED;

    /* Bluepad32: 0 = not reported, 1 (empty) .. 255 (full) */
    s->battery_known = view->pad == RX_PAD_READY && pad.battery != 0;
    s->battery_pct = s->battery_known ? (uint8_t)((pad.battery - 1u) * 100u / 254u) : 0;
    s->charging = false;

    if (rx_screen_version())            /* just switched on: which firmware this is, in place of the connection */
    {
        snprintf(s->name, sizeof(s->name), "VER");
        snprintf(s->detail, sizeof(s->detail), "%s", rx_screen_version());
    }
    else if (view->notice)
    {
        snprintf(s->name, sizeof(s->name), "STICK FIX");
        snprintf(s->detail, sizeof(s->detail), view->notice == RX_NOTICE_FIX_ON ? "ON" : "OFF");
    }
    (void)now_ms;
}

/* Reports per second from the pad, in the link box */
static void fill_link(ui_link_t *l, const rx_screen_view_t *view, uint32_t now_ms)
{
    static uint32_t t0, n0;
    static int16_t rate = -1;
    rx_pad_info_t pad;
    rx_screen_pad_info(&pad);
    if (t0 == 0 || now_ms - t0 >= 1000u)
    {
        if (t0 != 0)
            rate = (int16_t)((pad.reports - n0) * 1000u / (now_ms - t0));
        t0 = now_ms | 1u;
        n0 = pad.reports;
    }
    snprintf(l->label, sizeof(l->label), "%s", (RX_TFT_ROTATION & 1) ? "Controller link" : "Pad link");  /* portrait: narrow box */
    l->latency_ms = -1;
    l->reports_per_s = view->pad == RX_PAD_READY ? rate : -1;
}

/* What the console sees on this port */
static void fill_maple(ui_maple_t *m, uint32_t now_ms)
{
    static uint32_t frames, last_ms;
    static bool seen;
    uint32_t f = maple_port_frames_rx();
    if (f != frames)
    {
        frames = f;
        last_ms = now_ms;
        seen = true;
    }
    bool talking = seen && now_ms - last_ms < RX_TFT_CONSOLE_MS;
    m->main_dev = talking ? UI_DEV_CONTROLLER : UI_DEV_SEARCHING;
    m->slot1 = talking ? UI_DEV_VMU : UI_DEV_EMPTY;
    m->slot2 = talking ? UI_DEV_RUMBLE : UI_DEV_EMPTY;
}

/* Game, bank and SD card: as dw_tft_local.c's collect_receiver(), from the status sent to a Dreamwave */
static void fill_game_sd(dw_ui_state_t *s, const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir,
                         uint32_t now_ms)
{
    dw_link_status_t ls;
    rx_link_build_status(view, st, game_dir, now_ms, &ls);

    ui_game_t *g = &s->game;
    g->valid = true;
    snprintf(g->game_id, sizeof(g->game_id), "%.*s", (int)sizeof(g->game_id) - 1, ls.game_id);
    if (ls.title[0])
        snprintf(g->title, sizeof(g->title), "%.*s", (int)sizeof(g->title) - 1, ls.title);
    else
        snprintf(g->title, sizeof(g->title), "%.*s", (int)sizeof(g->title) - 1, ls.game_id);
    g->title_known = g->title[0] != '\0';
    g->bank = ls.bank;
    /* Until the banks have been looked at, or with no card, the bank in use (and the one being
     * switched to) is drawn as used rather than as empty. */
    g->banks_used = ls.banks_known ? ls.banks_used : (uint16_t)(1u << ls.bank | (ls.switching ? 1u << ls.next_bank : 0u));
    g->switching = ls.switching;
    g->next_bank = ls.next_bank;

    ui_sd_t *sd = &s->sd;
    sd->card = !ls.sd_available ? UI_SD_NO_CARD : ls.sd_error ? UI_SD_ERROR : UI_SD_OK;
    sd->free_mb = 0;
    sd->reading = ls.sd == DW_LINK_SD_READING;
    sd->writing = ls.sd == DW_LINK_SD_WRITING;
    sd->save = (sd->writing || ls.dirty) ? UI_SAVE_WRITING : UI_SAVE_SAFE;
    sd->save_bank = ls.bank;
    sd->save_pct = 0;
    sd->saved_known = st->saved_known;
    sd->saved_at_ms = st->saved_at_ms;      /* same clock as now_ms (ms since boot) */
}

void rx_tft_task(const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir, uint32_t now_ms)
{
    if (s_state == TFT_OFF)
    {
        s_state = start() ? TFT_OK : TFT_FAILED;
        printf("[screen] ST7789 %s\n", s_state == TFT_OK ? "started" : "could not be configured");
    }
    if (s_state != TFT_OK)
        return;

    dw_ui_state_t *s = dw_tft_state(&s_tft);
    fill_status(&s->status, view, now_ms);
    fill_game_sd(s, view, st, game_dir, now_ms);
    fill_maple(&s->maple, now_ms);
    fill_link(&s->link, view, now_ms);

    if (view->vmu)
    {
        /* The console's order is upside down compared with a VMU: turned 180 degrees, as on the OLED and the Dreamwave */
        for (int i = 0; i < VMU_BYTES; i++)
            s->vmu.bits[i] = rev8(view->vmu[VMU_BYTES - 1 - i]);
        s->vmu.valid = true;
    }

    dw_ui_task(&s_tft.ui, now_ms, RX_TFT_WIDGETS);
}

#endif /* RX_DISPLAY_ST7789 */
