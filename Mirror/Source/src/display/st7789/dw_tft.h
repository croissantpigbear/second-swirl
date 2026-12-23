/**
 * dw_tft.h
 *
 * Glue between the UI (dw_ui) and the ST7789 panel: owns the two scratch buffers, hands finished widget
 * rectangles to the DMA driver, and drives the UI from the main loop.
 *
 *     static dw_tft_t tft;
 *     dw_tft_init(&tft, NULL);                       // NULL = default wiring and settings
 *     ...
 *     dw_tft_state(&tft)->status.bt = UI_BT_CONNECTED;   // whenever something changes
 *     ...
 *     while (true) { async_context_poll(...); dw_tft_task(&tft); }
 *
 * Call everything from core0 (the same core that runs Bluetooth).
 */

#ifndef DW_TFT_H
#define DW_TFT_H

#include <stdbool.h>
#include <stdint.h>
#include "st7789.h"
#include "dw_ui.h"

typedef struct {
    st7789_t   panel;
    dw_ui_t    ui;
    uint16_t   scratch[2][DW_UI_SCRATCH_PX];    /* two buffers: one drawing while the other is on the wire */
    int        cur;             /* the one handed out last */
} dw_tft_t;

/** cfg = NULL uses st7789_config_default(). Returns false if the panel could not be configured. */
bool dw_tft_init(dw_tft_t *t, const st7789_config_t *cfg);

/** The state the UI draws. Write to it whenever data changes. */
static inline dw_ui_state_t *dw_tft_state(dw_tft_t *t) { return &t->ui.state; }

/** Redraw at most two changed widgets. Cheap when nothing changed; call every main-loop pass. */
void dw_tft_task(dw_tft_t *t);

/* ---- implemented in dw_tft_local.c (needs the controller firmware's headers) ---- */

/** Refresh the Bluetooth state and local Maple devices from the controller firmware. Cheap; call every pass. */
void dw_tft_collect_local(dw_tft_t *t);

/** Show a 192-byte VMU LCD image (48x32, 1 bpp, MSB left). Call from the L2CAP handler. */
void dw_tft_set_vmu_image(dw_tft_t *t, const uint8_t *bitmap192);

#endif /* DW_TFT_H */
