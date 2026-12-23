/**
 * rx_screen_draw.h
 *
 * What the receiver's 128x64 screen shows, and the pure function that draws it (no hardware). Shared with the Dreamwave
 * controller firmware, which draws the same picture from what the receiver sends it; keep the copies identical.
 * Layout: see rx_screen.h.
 */

#ifndef RX_SCREEN_DRAW_H_INCLUDED
#define RX_SCREEN_DRAW_H_INCLUDED

#include <stdint.h>
#include <stdbool.h>

#define RX_SCREEN_W      128
#define RX_SCREEN_H      64
#define RX_SCREEN_PAGES  (RX_SCREEN_H / 8)
#define RX_SCREEN_BYTES  (RX_SCREEN_W * RX_SCREEN_PAGES)    /* SSD1306 page format: fb[page * 128 + x], bit (y % 8) */

#define RX_SCREEN_BLINK_MS        400    /* half-period of anything that blinks */

typedef enum { RX_PAD_NONE = 0, RX_PAD_LINKING, RX_PAD_READY } rx_pad_t;
typedef enum { RX_SD_NONE = 0, RX_SD_OK, RX_SD_UNSAVED, RX_SD_WRITING, RX_SD_READING, RX_SD_ERROR } rx_sd_t;

enum { RX_NOTICE_NONE = 0, RX_NOTICE_FIX_ON, RX_NOTICE_FIX_OFF };     /* the Sonic Adventure stick fix, switched by hand */

/** Everything the screen shows. */
typedef struct {
    const uint8_t *vmu;         /* the console's LCD image, 192 bytes (row-major, MSB = left, set = dark), NULL = none yet */
    rx_pad_t       pad;
    rx_sd_t        sd;
    uint8_t        bank;        /* 0-9 */
    bool           switching;   /* a bank or game switch is in progress: show next_bank, blinking */
    uint8_t        next_bank;
    bool           blink_on;    /* blink phase */
    bool           banks_known; /* banks_used is right (otherwise no marks are drawn) */
    uint16_t       banks_used;  /* bit n: bank n holds a save */
    uint8_t        notice;      /* RX_NOTICE_*: a message over the VMU picture */
    uint8_t        pad_battery; /* the pad's battery (Bluepad32: 0 = not reported, 1..255), for the mirror */
} rx_screen_view_t;

/** Pure: draw the view into a page-format framebuffer. */
void rx_screen_render(const rx_screen_view_t *v, uint8_t fb[RX_SCREEN_BYTES]);

#endif /* RX_SCREEN_DRAW_H_INCLUDED */
