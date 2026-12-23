/**
 * dw_button.c: see dw_button.h.
 */

#include "dw_button.h"

/* Two steps. Debounce: a new level counts only after it has stayed the same for DW_BUTTON_DEBOUNCE_MS, because a button's
 * contacts bounce for a few ms. Then timing: how long the debounced press has lasted decides between SHORT and LONG.
 * Time differences are unsigned, so they stay right when the millisecond clock wraps (after 49 days). */
dw_button_event_t dw_button_update(dw_button_t *b, bool pressed, uint32_t now_ms)
{
    /* the raw level changed: start timing it */
    if (pressed != b->raw)
    {
        b->raw = pressed;
        b->raw_since = now_ms;
    }
    dw_button_event_t ev = DW_BUTTON_NONE;

    /* steady for long enough: this is the button's new state */
    if (b->raw != b->stable && (uint32_t)(now_ms - b->raw_since) >= DW_BUTTON_DEBOUNCE_MS)
    {
        b->stable = b->raw;
        if (b->stable)
        {
            b->pressed_at = now_ms;
            b->long_fired = false;
            return DW_BUTTON_DOWN;
        }
        else if (!b->long_fired)
            ev = DW_BUTTON_SHORT;       /* released, and it had not already counted as a long press */
    }

    /* still held: report LONG once */
    if (b->stable && !b->long_fired && (uint32_t)(now_ms - b->pressed_at) >= DW_BUTTON_LONG_MS)
    {
        b->long_fired = true;
        ev = DW_BUTTON_LONG;
    }
    return ev;
}
