/**
 * maple_rx_decode.c
 *
 * See maple_rx_decode.h.
 */

#include "maple_rx_decode.h"
#include "mpd_platform.h"

MPD_RAM_FUNC void mrx_init(mrx_t *d, uint8_t *buf, size_t cap)
{
    d->buf = buf;
    d->cap = cap;
    mrx_reset(d);
}

MPD_RAM_FUNC void mrx_reset(mrx_t *d)
{
    d->count = 0;
    d->expected = 0;
    d->prev = 0;
    d->started = false;
}

MPD_RAM_FUNC mrx_result_t mrx_feed(mrx_t *d, uint32_t fifo_word)
{
    uint8_t w = (uint8_t)(fifo_word & 0xFF);

    if (!d->started)
    {
        if ((w & 0xFC) != 0x84)             /* 1 0 0 0 0 1 x x */
            return MRX_BAD_START;
        d->started = true;
        d->count = 0;
        d->expected = 5;                    /* header + checksum, until the length byte says otherwise */
        d->prev = w;
        return MRX_MORE;
    }

    uint8_t b = (uint8_t)(((d->prev & 0x03) << 6) | ((w & 0xFC) >> 2));
    d->prev = w;

    if (d->count >= d->cap)
        return MRX_OVERFLOW;
    d->buf[d->count++] = b;

    if (d->count == 1)
    {
        d->expected = 5 + (size_t)b * 4;    /* header(4) + words*4 + checksum(1) */
        if (d->expected > d->cap)
            return MRX_OVERFLOW;
    }

    return d->count == d->expected ? MRX_DONE : MRX_MORE;
}
