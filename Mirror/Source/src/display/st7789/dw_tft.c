/**
 * dw_tft.c
 *
 * See dw_tft.h. The UI draws each changed rectangle into one buffer while the previous one is still being sent from the
 * other, so drawing and sending overlap.
 */

#include <string.h>

#include "pico/stdlib.h"
#include "dw_tft.h"

/* UI asks for a buffer: hand out the one that is not (or no longer) on the wire. */
static uint16_t *sink_acquire(void *ctx, size_t n_px)
{
    dw_tft_t *t = ctx;
    if (n_px > DW_UI_SCRATCH_PX)
        return NULL;
    t->cur ^= 1;
    return t->scratch[t->cur];
}

/* UI has finished a rectangle: send it */
static void sink_flush(void *ctx, int x, int y, int w, int h, uint16_t *px)
{
    dw_tft_t *t = ctx;
    st7789_write_rect(&t->panel, x, y, w, h, px);       /* waits for the previous rectangle, then starts DMA */
}

bool dw_tft_init(dw_tft_t *t, const st7789_config_t *cfg)
{
    st7789_config_t def;
    if (!cfg)
    {
        st7789_config_default(&def);
        cfg = &def;
    }
    memset(t, 0, sizeof(*t));
    if (!st7789_init(&t->panel, cfg))
        return false;

    dw_ui_sink_t sink = { sink_acquire, sink_flush, t };
    dw_ui_init(&t->ui, &sink);
    return true;
}

/* At most two widgets a call, so one pass of the main loop never takes long */
void dw_tft_task(dw_tft_t *t)
{
    dw_ui_task(&t->ui, to_ms_since_boot(get_absolute_time()), 2);
}
