/**
 * dw_button.c: see dw_button.h.
 */

#include "dw_button.h"

dw_button_event_t dw_button_update(dw_button_t *b, bool pressed, uint32_t now_ms)
{
    if (pressed != b->raw)
    {
        b->raw = pressed;
        b->raw_since = now_ms;
    }
    dw_button_event_t ev = DW_BUTTON_NONE;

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
            ev = DW_BUTTON_SHORT;
    }

    if (b->stable && !b->long_fired && (uint32_t)(now_ms - b->pressed_at) >= DW_BUTTON_LONG_MS)
    {
        b->long_fired = true;
        ev = DW_BUTTON_LONG;
    }
    return ev;
}
