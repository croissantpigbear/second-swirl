/**
 * dw_display.h
 *
 * SSD1306 128x64 I2C display driver.
 * Controller view:
 *  - Left 96 columns: a large live view of the controller: what the receiver is sending the Dreamcast.
 *  - Right 32 columns: status strip, top to bottom:
 *      Bluetooth icon (from dw_bt_connection_state()), the C and Z buttons (or, with a Dreamcast pad wired in, the
 *      Maple bus status: main/slot1/slot2), and this unit's battery.
 *
 * Receiver view: the receiver's own screen, mirrored from what it sends over the link.
 *
 * Reads `mpb` and `cond` (written by core1), so call dw_display_init() only after the Maple
 * state has left MP_DREAMCAST_STATE_INITIALIZING.
 */

#ifndef DW_DISPLAY_H
#define DW_DISPLAY_H

#include <stdint.h>
#include <stdbool.h>

/**
 * Initialize I2C and the SSD1306. Returns false if no display answered.
 * Call from core0.
 */
bool dw_display_init(void);

typedef enum { DW_VIEW_CONTROLLER = 0, DW_VIEW_RECEIVER } dw_view_t;

/** Show the controller view or the receiver's screen. Redraws everything on a change. */
void dw_display_set_view(dw_view_t v);
dw_view_t dw_display_view(void);

/**
 * Redraw whatever changed in the view being shown, then
 * send at most one page (~3ms at 400kHz) of any dirty region to the panel.
 * Call repeatedly from the main loop on core0.
 */
void dw_display_task(void);

#endif // DW_DISPLAY_H
