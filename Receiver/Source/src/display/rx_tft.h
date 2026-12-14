/**
 * rx_tft.h
 *
 * The receiver's ST7789 screen (build option RX_DISPLAY=ST7789): the Dreamwave screen unit's 320x240 picture
 * (display/st7789/, shared with that firmware), filled from what the receiver knows itself:
 *
 *   status bar   the controller: connected (its name, battery), connecting, or searching / pairing (GP22 window left)
 *   title, bank  the game and VMU bank, as sent to a Dreamwave
 *   VMU          the console's LCD image at 3x
 *   Maple bus    the controller, VMU and rumble pack the console sees ("searching" until the console talks to us)
 *   link         "Controller link": reports per second from the pad
 *   SD panel     card, saves and "safe to power off"
 *
 * Runs in core 1's service loop (vmu_storage_service), like the OLED. The panel is started on the first call.
 */

#ifndef RX_TFT_H_INCLUDED
#define RX_TFT_H_INCLUDED

#include <stdint.h>
#include "display/rx_screen_draw.h"
#include "maple/vmu_store.h"

void rx_tft_task(const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir, uint32_t now_ms);

#endif
