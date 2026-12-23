/**
 * maple_dev.h
 *
 * Maple bus *device* responder for the RP2040/RP2350 using the existing maple_rx / maple_tx PIO programs
 * (the same ones the mirror's source has). It receives a frame from the console, hands it to
 * mpd_handle_frame(), waits for the bus to go idle, and transmits the reply.
 *
 * Run it on a core of its own (core 0 in the receiver, from maple_run()):
 *     maple_dev_init(&m, &mpd, &cfg);          // any core
 *     multicore_launch_core1(core1_entry);     // core1_entry() calls maple_dev_run(&m)
 *
 * Hardware notes: both lines are high-Z whenever we are not transmitting, the bus pull-ups
 * are the console's, and the RX/TX programs mirror the host firmware's arrangement (RX pio0/SM0, TX pio1/SM0).
 */

#ifndef MAPLE_DEV_H
#define MAPLE_DEV_H

#include <stdint.h>
#include <stdbool.h>

#include "hardware/pio.h"
#include "mpd.h"
#include "maple_rx_decode.h"

typedef struct {
    uint     pin_base;          /* GPIO of Maple pin 1 (SDCKA). Pin 5 (SDCKB) must be pin_base + 1. Must be < 31. */
    PIO      rx_pio;            /* RX and TX must be in DIFFERENT PIO blocks: the two programs need 54 instructions, a block holds 32 */
    uint     rx_sm;
    PIO      tx_pio;
    uint     tx_sm;
    bool     internal_pullups;  /* enable the Pico's pull-ups on both lines (bench use; the console has its own) */
    uint32_t neutral_us;        /* bus must stay idle this long before we transmit a reply (default 50) */
    uint32_t rearm_us;          /* idle time required before re-arming the receiver (default 5) */
    uint32_t frame_timeout_us;  /* abandon a half-received frame after this long (default 8000) */
    int      debug_pin;         /* GPIO held high from "frame received" until "reply queued"; -1 = off */
} maple_dev_config_t;

typedef struct {
    uint32_t frames_rx;             /* complete frames received */
    uint32_t frames_tx;             /* replies transmitted */
    uint32_t bad_start;             /* first word was not a start-of-packet */
    uint32_t rx_timeouts;           /* frame started but never completed */
    uint32_t rx_overruns;           /* RX FIFO overflowed (this core was too slow / stalled) */
    uint32_t rx_overflows;          /* frame longer than the buffer */
    uint32_t bus_stuck;             /* bus never went idle */
    uint32_t tx_stall_timeouts;     /* TX state machine did not finish */
    uint32_t handler_us_last;       /* mpd_handle_frame() duration */
    uint32_t handler_us_max;
    uint32_t turnaround_us_last;    /* frame complete -> first reply byte queued */
    uint32_t turnaround_us_max;
} maple_dev_stats_t;

/* Enough FIFO words for the longest frame (one word per 8 decoded bits, plus the start pattern) */
#define MAPLE_DEV_RX_WORDS (MW_MAX_FRAME_BYTES + 64)

typedef struct {
    maple_dev_config_t cfg;
    mpd_t             *dev;
    uint               rx_offset;
    uint               tx_offset;
    mrx_t              dec;
    uint8_t            rx_buf[MW_MAX_FRAME_BYTES];
    /* RX FIFO words copied by DMA as they arrive (one per 8 bus bits), so a stall of this core never loses a frame */
    uint32_t           rx_words[MAPLE_DEV_RX_WORDS];
    uint32_t           rx_read;     /* rx_words[] consumed so far */
    int                rx_dma;      /* DMA channel */
    uint8_t            tx_buf[MW_MAX_FRAME_BYTES];
    maple_dev_stats_t  stats;
    bool               rx_live;     /* RX was re-armed the moment our last reply ended: don't restart it */
    bool               irq_off;     /* interrupts are off for the frame in progress and our reply */
    uint32_t           irq_saved;
} maple_dev_t;

/** Fill in defaults: pins 16/17, RX pio0/SM0, TX pio1/SM0, 50 us neutral time, no pull-ups, no debug pin. */
void maple_dev_config_default(maple_dev_config_t *cfg);

/** Load the PIO programs and configure the pins (high-Z). */
void maple_dev_init(maple_dev_t *m, mpd_t *dev, const maple_dev_config_t *cfg);

/**
 * One receive / handle / transmit cycle. Blocks until a frame (or an error) has been seen.
 * Returns true if a reply was transmitted.
 */
bool maple_dev_step(maple_dev_t *m);

/** Loop forever calling maple_dev_step(). The receiver has its own loop instead (maple_run). */
void maple_dev_run(maple_dev_t *m) __attribute__((noreturn));

#endif // MAPLE_DEV_H
