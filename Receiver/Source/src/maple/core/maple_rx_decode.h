/**
 * maple_rx_decode.h
 *
 * Turns the byte stream coming out of the maple_rx PIO program's RX FIFO into complete wire frames.
 * Pure C, no SDK, so it is unit-tested on a PC.
 *
 * The RX program pushes 8 bits at a time, but the start-of-packet pulses contribute the first 6 bits,
 * so every FIFO byte is offset from true byte alignment by 6 bits:
 *   word 0       = 1 0 0 0 0 1 d d    (6 start bits, then the first 2 data bits)
 *   data byte k  = (word[k] & 0x03) << 6 | (word[k+1] & 0xFC) >> 2
 * This is the same recovery read_maple() does in the host firmware.
 */

#ifndef MAPLE_RX_DECODE_H
#define MAPLE_RX_DECODE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

typedef enum {
    MRX_MORE = 0,       /* need more words */
    MRX_DONE,           /* a complete frame (header + payload + checksum) is in the buffer */
    MRX_BAD_START,      /* first word is not a start-of-packet pattern: resync */
    MRX_OVERFLOW        /* frame would not fit in the buffer */
} mrx_result_t;

typedef struct {
    uint8_t *buf;
    size_t   cap;
    size_t   count;     /* data bytes recovered so far */
    size_t   expected;  /* total bytes in this frame once the length byte is known */
    uint8_t  prev;
    bool     started;
} mrx_t;

void mrx_init(mrx_t *d, uint8_t *buf, size_t cap);

/** Forget any partial frame and wait for a new start-of-packet. */
void mrx_reset(mrx_t *d);

/** Feed one word from the RX FIFO (only the low 8 bits are used). */
mrx_result_t mrx_feed(mrx_t *d, uint32_t fifo_word);

/** Length in bytes of the frame in the buffer (valid after MRX_DONE). */
static inline size_t mrx_length(const mrx_t *d) { return d->count; }

#endif // MAPLE_RX_DECODE_H
