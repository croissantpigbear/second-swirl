/**
 * dw_button.h
 *
 * The unit's push buttons, each from a GPIO to GND (the Pico's pull-up holds it high):
 *   GP6  screen button      tap: switch between the main (receiver) view and the controller view
 *   GP7  bank +             press: the receiver moves to the next VMU bank
 *   GP8  bank -             press: the receiver moves to the previous VMU bank
 *
 * dw_button_update() is pure (debounce and timing only), so it can be tested on a PC. It reports DOWN when a press is
 * confirmed, SHORT when it is released before DW_BUTTON_LONG_MS, and LONG once when held that long.
 */

#ifndef DW_BUTTON_H
#define DW_BUTTON_H

#include <stdint.h>
#include <stdbool.h>

#define DW_BUTTON_PIN           6       /* screen */
#define DW_BUTTON_BANK_NEXT_PIN 7
#define DW_BUTTON_BANK_PREV_PIN 8
#define DW_BUTTON_DEBOUNCE_MS   25
#define DW_BUTTON_LONG_MS       800

typedef enum { DW_BUTTON_NONE = 0, DW_BUTTON_DOWN, DW_BUTTON_SHORT, DW_BUTTON_LONG } dw_button_event_t;

/** One button's memory between calls. All zero is a valid start (released). */
typedef struct {
    bool     stable;            /* debounced: pressed */
    bool     raw;               /* the last raw reading */
    uint32_t raw_since;         /* when the raw reading last changed */
    uint32_t pressed_at;        /* when the current press was confirmed */
    bool     long_fired;        /* LONG already reported for this press */
} dw_button_t;

/** Feed the raw reading (true = pressed) and the time; returns what happened. Call often (every few ms). */
dw_button_event_t dw_button_update(dw_button_t *b, bool pressed, uint32_t now_ms);

#endif /* DW_BUTTON_H */
