/**
 * rx_screen.h
 *
 * The receiver's 128x64 SSD1306 (or SH1106) screen:
 *
 *   x 0..95    what a real VMU would show: the console's 48x32 LCD image at 2x, turned 180 degrees the right way up
 *   x 97       divider
 *   x 99..127  status strip, top to bottom:
 *                y  1..11  controller: pad icon + tick (ready), blinking tick (linking), cross (none)
 *                y 15..27  SD card:    card icon + tick (all saved), dot (unsaved changes), arrow (reading/writing),
 *                                      blinking "!" (last card operation failed), cross (no card)
 *                y 31      divider
 *                y 33..62  "BANK" and the live bank number 0-9 (blinks the new number while a switch is in progress)
 *
 * Everything runs on core 1. The Bluetooth callbacks (BTstack context) only set flags; rx_screen_task() runs in core 1's thread
 * loop, renders the whole screen into RAM (cheap) and sends only the changed column spans over I2C, a few pages per call.
 */

#ifndef RX_SCREEN_H_INCLUDED
#define RX_SCREEN_H_INCLUDED

#include <stdint.h>
#include <stdbool.h>
#include "maple/vmu_store.h"

#include "display/rx_screen_draw.h"

#define RX_SCREEN_PAGES_PER_CALL  4      /* bounds one call to roughly 15 ms of I2C at 400 kHz */
#define RX_SCREEN_ACTIVITY_MS     600    /* how long the read/write arrow stays up after a card operation */
#define RX_SCREEN_MAX_PADS        4

/* ---- Bluetooth side (bt.c's Bluepad32 callbacks; `dev` is the uni_hid_device_t pointer) ---- */
void     rx_screen_pad_connected(const void *dev);
void     rx_screen_pad_ready(const void *dev);
void     rx_screen_pad_disconnected(const void *dev);
rx_pad_t rx_screen_pad_state(void);
/** Every report from the pad that drives the console: its name and Bluepad32 battery (0 = not reported, 1..255). */
void     rx_screen_pad_report(const char *name, uint8_t battery);

/** What rx_screen_pad_report() last noted, and how many reports so far (for the ST7789 screen). */
typedef struct { char name[24]; uint8_t battery; uint32_t reports; } rx_pad_info_t;
void     rx_screen_pad_info(rx_pad_info_t *out);

/* ---- core 1 thread loop ---- */
/** Work out the SD state from the storage status, tracking read/write activity between calls. */
rx_sd_t rx_screen_sd_state(const vmu_store_status_t *st, uint32_t now_ms);

/** Build the view, render, and send changed spans to the panel (at most RX_SCREEN_PAGES_PER_CALL pages). */
void rx_screen_task(const uint8_t *vmu192_or_null, const vmu_store_status_t *st, uint32_t now_ms);

/** The view drawn by the last rx_screen_task() call (for the controller link). */
const rx_screen_view_t *rx_screen_last_view(void);

/** Forget what is on the panel so the next calls redraw all of it (also the state at start-up). */
void rx_screen_invalidate(void);

#endif /* RX_SCREEN_H_INCLUDED */
