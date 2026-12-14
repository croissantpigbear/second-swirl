/**
 * wave_model.h
 *
 * Model of the maple_tx / maple_rx PIO programs, transcribed from the .pio sources, at the level of
 * pin-state sequences (A = GPIO pin_base = bit0, B = pin_base+1 = bit1). The RX loop runs ~4 cycles per
 * sample against TX states of >= 1 cycle at ~9x the clock divider, so every TX state is seen by RX.
 *
 * wave_tx_states(): pin states the TX program produces for a byte stream
 * wave_rx_words():  FIFO words the RX program pushes for a pin-state sequence
 */
#ifndef WAVE_MODEL_H
#define WAVE_MODEL_H
#include <stdint.h>
#include <stddef.h>
#include <assert.h>

#define WAVE_MAX_STATES 60000

static size_t wave_tx_states(const uint8_t *data, size_t n, uint8_t *st, size_t cap)
{
    size_t k = 0;
#define PUSH(v) do { assert(k < cap); st[k++] = (uint8_t)(v); } while (0)
    size_t nbits = n * 8, idx = 0;

    PUSH(3);                                    /* start: set pins 3 [1] */
    for (int y = 3; y >= 0; y--) { PUSH(2); PUSH(0); }  /* sop x4 */
    PUSH(2); PUSH(3);

    for (;;)
    {
        int x = (data[idx >> 3] >> (7 - (idx & 7))) & 1; idx++;
        PUSH(1);                                /* phase1 */
        if (x) { PUSH(3); PUSH(2); } else { PUSH(0); }
        PUSH(2);                                /* phase1_reset */
        x = (data[idx >> 3] >> (7 - (idx & 7))) & 1; idx++;
        PUSH(2);                                /* phase2 */
        if (x) { PUSH(3); PUSH(1); } else { PUSH(0); }
        if (idx >= nbits) break;
    }
    PUSH(3); PUSH(1); PUSH(0); PUSH(1); PUSH(0); PUSH(1);   /* eop */
#undef PUSH
    return k;
}

static size_t wave_rx_words(const uint8_t *st, size_t ns, uint32_t *words, size_t cap)
{
    size_t k = 0;
    uint32_t acc = 0;
    int nb = 0;
    uint8_t x = st[0];

    for (size_t i = 1; i < ns; i++)
    {
        uint8_t y = st[i];
        if (y == x)
            continue;                           /* RX only reacts to changes */
        int bit = -1;
        if (x != 0)
        {
            if (y == 0) bit = 0;                /* both low: a 0 */
            else if (y == 1 || y == 2) bit = 1; /* one line left high: a 1 */
        }                                       /* rising out of both-low, or y == 3: no bit */
        if (bit >= 0)
        {
            acc = (acc << 1) | (uint32_t)bit;
            if (++nb == 8)
            {
                assert(k < cap);
                words[k++] = acc;
                acc = 0; nb = 0;
            }
        }
        x = y;
    }
    return k;
}
#endif
