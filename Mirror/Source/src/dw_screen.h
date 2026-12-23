/**
 * dw_screen.h
 *
 * The controller's screen, whichever one the firmware was built for (CMake option DW_DISPLAY):
 *
 *   SSD1306  128x64 I2C OLED on GP4 (SDA) / GP5 (SCL). For testing.            -> display/ssd1306/
 *   ST7789   2" 320x240 SPI TFT (GMT020-02) on GP10/11/13/14/15.               -> display/st7789/
 *   NONE     no screen: only the bank buttons work.
 *
 * The buttons are handled here too (dw_button.h): a tap on GP6 switches between the main (receiver)
 * view and the controller view; GP7 / GP8 ask the receiver for the next / previous VMU bank (any screen, or none).
 *
 * All calls are from core0 (the Bluetooth loop).
 */

#ifndef DW_SCREEN_H
#define DW_SCREEN_H

#include <stdint.h>

/** Start the screen and the buttons. Call after Bluetooth has started. Does nothing harmful if no screen is wired. */
void dw_screen_init(void);

/** Update whatever changed. Call on every pass of the main loop. */
void dw_screen_task(void);

/**
 * A VMU LCD image arrived (192 bytes, 48x32, 1 bpp, in the order the console sends it to a VMU).
 * The console's order is upside down compared with how a VMU shows it, so it is turned 180 degrees here
 * (DW_SCREEN_VMU_ROTATE_180, as on the receiver).
 */
void dw_screen_vmu(const uint8_t *bitmap192);

/** The 180-degree turn on its own (exposed for tests). `out` must not overlap `in`. */
void dw_screen_rotate180(const uint8_t *in, uint8_t *out);

#endif /* DW_SCREEN_H */
