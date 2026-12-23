/**
 * dw_tft_local.c
 *
 * Fills in the parts of the UI state that the controller-side firmware already knows: the Bluetooth
 * connection state and the devices found on the local Maple bus, plus the game, bank and SD card the receiver sends
 * over the link (dw_link.h), including whether the console is polling the receiver, the pad's report rate and the link round
 * trip (dw_link_latency_ms) and the controller's battery, and the unit's own battery (dw_battery.h).
 *
 * It only copies values into the UI's state; it draws nothing. dw_ui.c notices what changed and redraws just that.
 *
 * Kept in its own file because it depends on the controller firmware's headers (dw_bt_hid.h, maple.h).
 */

#include <stdio.h>
#include <string.h>

#include "dw_tft.h"
#include "dw_bt_hid.h"
#include "maple.h"
#include "dw_link.h"
#include "dw_battery.h"
#include "dw_config.h"
#include "display/rx_screen_draw.h"      /* RX_NOTICE_* */
#include "pico/time.h"

extern mp_dreamcast_t *mpb;     /* defined in main.c, written by core1 */

/* The Maple code's device types in the UI's terms */
static ui_dev_t dev_kind(mp_peripheral_type_t t)
{
    switch (t)
    {
        case MP_PERIPHERAL_CONTROLLER:  return UI_DEV_CONTROLLER;
        case MP_PERIPHERAL_VMU:         return UI_DEV_VMU;
        case MP_PERIPHERAL_RUMBLE_PAK:  return UI_DEV_RUMBLE;
        default:                        return UI_DEV_EMPTY;
    }
}

/* What the receiver last told us. Only rewritten when something arrived, so the UI's change detection stays quiet. */
static void collect_receiver(dw_ui_state_t *s)
{
    static uint32_t seen_seq = 0xFFFFFFFFu;
    static uint32_t seen_ms;
    dw_link_status_t ls;
    uint32_t at = 0;
    bool have = dw_link_status(&ls, &at);
    if (dw_link_seq() == seen_seq && (!have || at == seen_ms))
        return;
    seen_seq = dw_link_seq();
    seen_ms = at;

    if (!have)
    {
        s->status.host[0] = '\0';
        s->game.valid = false;
        memset(&s->sd, 0, sizeof(s->sd));       /* UI_SD_UNKNOWN: "waiting for receiver" */
        s->link.reports_per_s = -1;
        s->link.pad_battery_pct = -1;
#if !DW_MAPLE_HOST
        s->maple.main_dev = s->maple.slot1 = s->maple.slot2 = UI_DEV_EMPTY;
#endif
        return;
    }

    snprintf(s->status.host, sizeof(s->status.host), "receiver");

    ui_game_t *g = &s->game;
    g->valid = true;
    snprintf(g->game_id, sizeof(g->game_id), "%.*s", (int)sizeof(g->game_id) - 1, ls.game_id);
    if (ls.title[0])
        snprintf(g->title, sizeof(g->title), "%.*s", (int)sizeof(g->title) - 1, ls.title);
    else
        snprintf(g->title, sizeof(g->title), "%.*s", (int)sizeof(g->title) - 1, ls.game_id);
    g->title_known = g->title[0] != '\0';
    g->bank = ls.bank;
    /* An older receiver doesn't say which banks hold saves: the bank in use (and the one being
     * switched to) is drawn as used rather than as empty. */
    g->banks_used = ls.banks_known ? ls.banks_used : (uint16_t)(1u << ls.bank | (ls.switching ? 1u << ls.next_bank : 0u));
    g->switching = ls.switching;
    g->next_bank = ls.next_bank;

    ui_sd_t *sd = &s->sd;
    sd->card = !ls.sd_available ? UI_SD_NO_CARD : ls.sd_error ? UI_SD_ERROR : UI_SD_OK;
    sd->free_mb = 0;                            /* not reported */
    sd->reading = ls.sd == DW_LINK_SD_READING;
    sd->writing = ls.sd == DW_LINK_SD_WRITING;
    /* changes not on the card yet are as unsafe to power off as a save in progress */
    sd->save = (sd->writing || ls.dirty) ? UI_SAVE_WRITING : UI_SAVE_SAFE;
    sd->save_bank = ls.bank;
    sd->save_pct = 0;                           /* progress not reported */
    sd->saved_known = ls.saved_age_s != DW_LINK_SAVED_AGE_UNKNOWN;
    /* the receiver sends an age (its clock isn't ours): turn it into a time on this unit's clock. For a save from before
     * this unit was switched on that is "before zero" and wraps; dw_ui.c allows for it. */
    sd->saved_at_ms = at - (uint32_t)ls.saved_age_s * 1000u;

    /* The pad playing the game: its reports a second as the receiver counts them */
    s->link.reports_per_s = ls.pad_reports_per_s == DW_LINK_RATE_UNKNOWN ? -1
                          : (int16_t)(ls.pad_reports_per_s < 9999 ? ls.pad_reports_per_s : 9999);
    /* ... and its battery, as the receiver hears it (0 = not reported; 1 empty .. 255 full) */
    s->link.pad_battery_pct = ls.pad_battery ? (int16_t)((ls.pad_battery - 1u) * 100u / 254u) : -1;
#if !DW_MAPLE_HOST
    /* No pad port on this unit: show what the receiver offers the Dreamcast once the console is polling it */
    s->maple.main_dev = ls.console_active ? UI_DEV_CONTROLLER : UI_DEV_SEARCHING;
    s->maple.slot1 = ls.console_active ? UI_DEV_VMU : UI_DEV_EMPTY;
    s->maple.slot2 = ls.console_active ? UI_DEV_RUMBLE : UI_DEV_EMPTY;
#endif
}

/* Everything the UI shows, gathered from the other modules. Called on every pass of the main loop. */
void dw_tft_collect_local(dw_tft_t *t)
{
    dw_ui_state_t *s = dw_tft_state(t);

    switch (dw_bt_connection_state())
    {
        case DW_BT_STATE_CONNECTED:    s->status.bt = UI_BT_CONNECTED;    break;
        case DW_BT_STATE_PAIRING:      s->status.bt = UI_BT_PAIRING;      break;
        case DW_BT_STATE_RECONNECTING: s->status.bt = UI_BT_RECONNECTING; break;
        default:                       s->status.bt = UI_BT_DISCONNECTED; break;
    }

#if DW_MAPLE_HOST
    if (mpb)
    {
        s->maple.main_dev = (mpb->state == MP_DREAMCAST_STATE_RUNNING)
                              ? dev_kind(mpb->peripherals[0].type) : UI_DEV_SEARCHING;
        if (s->maple.main_dev == UI_DEV_EMPTY)
            s->maple.main_dev = UI_DEV_SEARCHING;
        s->maple.slot1 = dev_kind(mpb->peripherals[1].type);
        s->maple.slot2 = dev_kind(mpb->peripherals[2].type);
    }
#else
    (void)dev_kind;                         /* screen unit: the Maple box shows the receiver's side (collect_receiver) */
#endif

    s->link.show_pad_battery = true;        /* the controller's battery, in the link box (collect_receiver) */

    /* This unit's battery: from the fuel gauge, or VSYS (dashes while USB power hides it, or with neither) */
    dw_battery_t bat = dw_battery_get();
    s->status.battery_known = bat.present && bat.pct_known;
    s->status.battery_pct = s->status.battery_known ? bat.pct : 0;
    s->status.charging = bat.present && bat.charging;
    /* No reading at all: for the first 3 minutes after power-on the status bar says why ("GAUGE  no reply"), to help
     * with the wiring. After that it goes back to normal, so a unit built without a gauge isn't nagged. */
    char why[24];
    dw_battery_diag_text(&bat, why, sizeof(why));
    /* just switched on: which firmware this is (only "VER", as the upright screen's bar is narrow) */
    if (to_ms_since_boot(get_absolute_time()) < DW_VERSION_SHOW_MS)
    {
        snprintf(s->status.name, sizeof(s->status.name), "VER");
        snprintf(s->status.detail, sizeof(s->status.detail), "%s", DW_FW_VERSION);
    }
    else if (why[0] && to_ms_since_boot(get_absolute_time()) < DW_BATTERY_DIAG_SHOW_MS)
    {
        snprintf(s->status.name, sizeof(s->status.name), "GAUGE");
        snprintf(s->status.detail, sizeof(s->status.detail), "%s", why);
    }
    else
        s->status.name[0] = s->status.detail[0] = '\0';

    collect_receiver(s);

    /* something was just switched by hand on the pad (SELECT + d-pad): the receiver says what, for a moment */
    dw_link_status_t ls;
    if (dw_link_status(&ls, NULL) && ls.notice != RX_NOTICE_NONE && to_ms_since_boot(get_absolute_time()) >= DW_VERSION_SHOW_MS)
    {
        snprintf(s->status.name, sizeof(s->status.name), "STICK FIX");
        snprintf(s->status.detail, sizeof(s->status.detail), ls.notice == RX_NOTICE_FIX_ON ? "ON" : "OFF");
    }

    /* The controller view: what the receiver is sending the Dreamcast (streamed only while that view is showing) */
    dw_link_pad_t lp;
    ui_pad_t *pd = &s->pad;
    if (dw_link_pad(&lp))
    {
        pd->valid = true;
        pd->held = (uint16_t)(~lp.buttons & (DW_LINK_BTN_C | DW_LINK_BTN_B | DW_LINK_BTN_A | DW_LINK_BTN_START |
                                             DW_LINK_BTN_UP | DW_LINK_BTN_DOWN | DW_LINK_BTN_LEFT | DW_LINK_BTN_RIGHT |
                                             DW_LINK_BTN_Z | DW_LINK_BTN_Y | DW_LINK_BTN_X));
        pd->lt = lp.left_trigger;  pd->rt = lp.right_trigger;
        pd->jx = lp.joy_x;  pd->jy = lp.joy_y;  pd->j2x = lp.joy2_x;  pd->j2y = lp.joy2_y;
    }
    else
        pd->valid = false;
    int32_t lat = dw_link_latency_ms();     /* round trip to the receiver and back */
    s->link.latency_ms = (int16_t)(lat < 0 ? -1 : lat < 9999 ? lat : 9999);
}

/** Called from l2cap_packet_handler when a 192-byte VMU image arrives. */
void dw_tft_set_vmu_image(dw_tft_t *t, const uint8_t *bitmap192)
{
    dw_ui_state_t *s = dw_tft_state(t);
    memcpy(s->vmu.bits, bitmap192, DW_UI_VMU_BYTES);
    s->vmu.valid = true;
}
