/**
 * maple_dev.c
 *
 * Maple bus device responder. See maple_dev.h.
 *
 * Sequence for each frame:
 *   1. arm RX (restart the state machine; it waits for both lines idle, then decodes edges)
 *   2. collect FIFO words into a frame (maple_rx_decode)
 *   3. stop RX immediately, so the console's end-of-packet pulses are not decoded as a new frame
 *   4. mpd_handle_frame() builds the reply while the console finishes its end sequence
 *   5. wait until both lines have been high for neutral_us (the console releases the bus, then a real
 *      device waits a little over 50 us before answering)
 *   6. drive both lines high, enable the outputs, stream the reply into the TX state machine,
 *      wait for it to finish, and release the lines to high-Z
 *
 * The console waits only a few hundred microseconds for an answer, which is why this runs from RAM, with interrupts off from
 * the start of a frame to the end of the reply.
 *
 * The same TX program the host firmware uses to talk to real peripherals is used for replies; the model in
 * tests/core/ shows its waveform decodes through the RX program into the same start pattern in both directions.
 */

#include <string.h>

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/gpio.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "hardware/dma.h"

/* Always the Dreamwave programs (pio/). They need 24 + 30 instructions, so RX and TX must live in different PIO blocks
 * (one block holds 32). */
#include "maple_rx.pio.h"
#include "maple_tx.pio.h"

#include "maple_dev.h"
#include "mpd_platform.h"

/* Same clock choices as the host firmware (maple.h). The TX divider is derived from the system clock so it
 * stays correct if the clock changes: 8.904 at 150 MHz is a 59.36 ns PIO cycle. */
#define MAPLE_RX_CLOCK_DIVIDER   1.0f
#define MAPLE_TX_CYCLE_NS        59.36f

#define NEUTRAL_STUCK_LIMIT_US   20000u     /* give up waiting for an idle bus after this long */
#define TX_DONE_TIMEOUT_US       3000u      /* TX FIFO drain + end sequence, with plenty of margin */

typedef enum {
    RX_DONE = 0,
    RX_BAD_START,
    RX_OVERFLOW,
    RX_OVERRUN,
    RX_TIMEOUT
} rx_status_t;

void maple_dev_config_default(maple_dev_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->pin_base = 16;
    cfg->rx_pio = pio0;
    cfg->rx_sm = 0;
    cfg->tx_pio = pio1;
    cfg->tx_sm = 0;
    cfg->internal_pullups = false;
    cfg->neutral_us = 50;
    cfg->rearm_us = 5;
    cfg->frame_timeout_us = 8000;
    cfg->debug_pin = -1;
}

void maple_dev_init(maple_dev_t *m, mpd_t *dev, const maple_dev_config_t *cfg)
{
    memset(m, 0, sizeof(*m));
    m->cfg = *cfg;
    m->dev = dev;

    const uint pin = cfg->pin_base;
    const uint32_t mask = 3u << pin;

    if (cfg->internal_pullups)
    {
        gpio_pull_up(pin);
        gpio_pull_up(pin + 1);
    }

    /* Claim the state machines so nothing else (e.g. the CYW43 driver, which picks a free PIO at init) can take them.
     * Panics if they are already in use, which is the right outcome: two users of one state machine never work. */
    pio_sm_claim(cfg->rx_pio, cfg->rx_sm);
    pio_sm_claim(cfg->tx_pio, cfg->tx_sm);

    /* RX first, then TX (TX init hands both pins to its PIO block; the RX block still sees their levels) */
    m->rx_offset = pio_add_program(cfg->rx_pio, &maple_rx_program);
    maple_rx_program_init(cfg->rx_pio, cfg->rx_sm, m->rx_offset, pin, MAPLE_RX_CLOCK_DIVIDER);
    pio_sm_set_enabled(cfg->rx_pio, cfg->rx_sm, false);     /* armed per frame */
#ifdef PIO_SM0_SHIFTCTRL_IN_COUNT_BITS
    /* RP2350: let the RX program see ONLY the two Maple pins. Without this, `mov x, pins` reads all 32 GPIOs from pin_base
     * up, so any other pin that is high (a pulled-up button, the wireless chip's bus) makes every sample look like noise.
     * The Dreamwave init already does this; repeated here so it cannot be lost. */
    cfg->rx_pio->sm[cfg->rx_sm].shiftctrl =
        (cfg->rx_pio->sm[cfg->rx_sm].shiftctrl & ~PIO_SM0_SHIFTCTRL_IN_COUNT_BITS) | (2u << PIO_SM0_SHIFTCTRL_IN_COUNT_LSB);
#endif

    m->tx_offset = pio_add_program(cfg->tx_pio, &maple_tx_program);
    float div = (float)clock_get_hz(clk_sys) * (MAPLE_TX_CYCLE_NS * 1e-9f);
    maple_tx_program_init(cfg->tx_pio, cfg->tx_sm, m->tx_offset, pin, div);
    pio_sm_set_enabled(cfg->tx_pio, cfg->tx_sm, false);

    /* Both lines high-Z until we have something to say */
    pio_sm_set_pindirs_with_mask(cfg->tx_pio, cfg->tx_sm, 0, mask);

    if (cfg->debug_pin >= 0)
    {
        gpio_init((uint)cfg->debug_pin);
        gpio_set_dir((uint)cfg->debug_pin, GPIO_OUT);
        gpio_put((uint)cfg->debug_pin, 0);
    }

    mrx_init(&m->dec, m->rx_buf, sizeof(m->rx_buf));

    /* RX FIFO -> rx_words[] by DMA. The FIFO holds 8 words (about 32 us of bus); with the DMA draining it, the core can be
     * held up (an interrupt, the other core pausing it) for the length of a whole frame without losing anything. */
    m->rx_dma = dma_claim_unused_channel(true);
}

/* ---------------------------------------------------------------- helpers */

MPD_RAM_FUNC static void debug_pin(const maple_dev_t *m, bool v)
{
    if (m->cfg.debug_pin >= 0)
        gpio_put((uint)m->cfg.debug_pin, v);
}

/** Wait until both lines have been high for `stable_us`. Returns false if the bus never went idle. */
MPD_RAM_FUNC static bool wait_bus_neutral(maple_dev_t *m, uint32_t stable_us)
{
    const uint32_t mask = 3u << m->cfg.pin_base;
    const uint32_t start = time_us_32();
    uint32_t high_since = 0;
    bool high = false;

    for (;;)
    {
        uint32_t now = time_us_32();

        if ((gpio_get_all() & mask) == mask)
        {
            if (!high)
            {
                high = true;
                high_since = now;
            }
            if ((uint32_t)(now - high_since) >= stable_us)
                return true;
        }
        else
        {
            high = false;
        }

        if ((uint32_t)(now - start) >= NEUTRAL_STUCK_LIMIT_US)
        {
            m->stats.bus_stuck++;
            return false;
        }
    }
}

/* Everything for receiving the next frame except starting the state machine (which must be stopped). */
MPD_RAM_FUNC static void rx_prepare(maple_dev_t *m)
{
    PIO pio = m->cfg.rx_pio;
    const uint sm = m->cfg.rx_sm;

    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_exec(pio, sm, pio_encode_jmp(m->rx_offset));
    pio->fdebug = 1u << (PIO_FDEBUG_RXSTALL_LSB + sm);      /* clear the sticky overrun flag */
    mrx_reset(&m->dec);

    /* (Re)start the DMA into rx_words[]; nothing moves until the state machine is enabled and pushes */
    dma_channel_abort((uint)m->rx_dma);
    dma_channel_config c = dma_channel_get_default_config((uint)m->rx_dma);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, false));
    dma_channel_configure((uint)m->rx_dma, &c, m->rx_words, &pio->rxf[sm], MAPLE_DEV_RX_WORDS, true);
    m->rx_read = 0;
}

MPD_RAM_FUNC static void rx_arm(maple_dev_t *m)
{
    rx_prepare(m);
    pio_sm_set_enabled(m->cfg.rx_pio, m->cfg.rx_sm, true);
}

MPD_RAM_FUNC static void rx_stop(maple_dev_t *m)
{
    pio_sm_set_enabled(m->cfg.rx_pio, m->cfg.rx_sm, false);
    dma_channel_abort((uint)m->rx_dma);
}

/** Collect one frame from the RX FIFO. Blocks until a frame, an error, or a mid-frame timeout. */
MPD_RAM_FUNC static rx_status_t rx_collect(maple_dev_t *m)
{
    PIO pio = m->cfg.rx_pio;
    const uint sm = m->cfg.rx_sm;
    const uint32_t overrun_bit = 1u << (PIO_FDEBUG_RXSTALL_LSB + sm);
    bool started = false;
    uint32_t deadline = 0;

    for (;;)
    {
        uint32_t arrived = MAPLE_DEV_RX_WORDS - dma_channel_hw_addr((uint)m->rx_dma)->transfer_count;
        if (m->rx_read < arrived)
        {
            uint32_t w = ((volatile uint32_t *)m->rx_words)[m->rx_read++];
            mrx_result_t r = mrx_feed(&m->dec, w);

            if (r == MRX_DONE)
                return RX_DONE;
            if (r == MRX_BAD_START)
                return RX_BAD_START;
            if (r == MRX_OVERFLOW)
                return RX_OVERFLOW;

            if (!started)
            {
                /* A frame has begun: from here until our reply has gone, nothing may interrupt this core. The RX FIFO
                 * holds only ~32 us of bus time and the TX FIFO ~32 us of reply, so an interrupt handler (or the other
                 * core pausing this one to write flash) at the wrong moment lost part of a command, or cut a reply short
                 * with a bad checksum: either way the console saw no controller for a moment. Restored in irq_on(). */
                m->irq_saved = save_and_disable_interrupts();
                m->irq_off = true;
                started = true;
                deadline = time_us_32() + m->cfg.frame_timeout_us;
            }
            if (pio->fdebug & overrun_bit)
                return RX_OVERRUN;
        }
        else if (arrived >= MAPLE_DEV_RX_WORDS)
        {
            return RX_OVERFLOW;                 /* longer than any real frame: noise */
        }
        else if (started && (int32_t)(time_us_32() - deadline) >= 0)
        {
            return RX_TIMEOUT;
        }
    }
}

/** Transmit tx_buf[0..n). t_done is when the incoming frame completed (for the turnaround statistic). */
MPD_RAM_FUNC static void tx_send(maple_dev_t *m, size_t n, uint32_t t_done)
{
    PIO pio = m->cfg.tx_pio;
    const uint sm = m->cfg.tx_sm;
    const uint32_t mask = 3u << m->cfg.pin_base;
    const uint32_t stall_bit = 1u << (PIO_FDEBUG_TXSTALL_LSB + sm);

    /* Known state: stopped, empty, at the first instruction */
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_exec(pio, sm, pio_encode_jmp(m->tx_offset));

    /* Drive both lines high BEFORE enabling the outputs so the bus sees no glitch */
    pio_sm_set_pins_with_mask(pio, sm, mask, mask);
    pio_sm_set_pindirs_with_mask(pio, sm, mask, mask);
    pio_sm_set_enabled(pio, sm, true);

    /* The program blocks on `pull` until the first byte arrives, so the start sequence begins now */
    for (size_t i = 0; i < n; i++)
    {
        pio_sm_put_blocking(pio, sm, (uint32_t)m->tx_buf[i] << 24);
        if (i == 0)
        {
            uint32_t ta = time_us_32() - t_done;
            m->stats.turnaround_us_last = ta;
            if (ta > m->stats.turnaround_us_max)
                m->stats.turnaround_us_max = ta;
            debug_pin(m, false);
        }
    }

    /* Get the receiver ready while the reply goes out (it stays stopped: it must not decode our own frame) */
    rx_prepare(m);

    /* Wait for the FIFO to drain, then for the end sequence to finish (SM stalls on `pull` again) */
    const uint32_t t_wait = time_us_32();
    while (!pio_sm_is_tx_fifo_empty(pio, sm))
        tight_loop_contents();

    pio->fdebug = stall_bit;
    while (!(pio->fdebug & stall_bit))
    {
        if ((uint32_t)(time_us_32() - t_wait) >= TX_DONE_TIMEOUT_US)
        {
            m->stats.tx_stall_timeouts++;
            break;
        }
        tight_loop_contents();
    }

    /* Release the bus and start listening at once. The console may send its next frame straight after our reply
     * (Windows CE games do, e.g. the next VMU command right after GET_MEDIA_INFO); restarting the receiver later, at the
     * top of the next step, missed the start of that frame, and Windows CE then gave up on the VMU. */
    pio_sm_set_pindirs_with_mask(pio, sm, 0, mask);
    pio_sm_set_enabled(m->cfg.rx_pio, m->cfg.rx_sm, true);
    m->rx_live = true;
    pio_sm_set_enabled(pio, sm, false);
}

/* Interrupts back on, if rx_collect() turned them off */
MPD_RAM_FUNC static void irq_on(maple_dev_t *m)
{
    if (m->irq_off)
    {
        m->irq_off = false;
        restore_interrupts(m->irq_saved);
    }
}

/* ---------------------------------------------------------------- public API */

MPD_RAM_FUNC bool maple_dev_step(maple_dev_t *m)
{
    if (!m->rx_live)
        rx_arm(m);                              /* else: already listening since our last reply ended */
    m->rx_live = false;
    rx_status_t st = rx_collect(m);
    rx_stop(m);                                 /* ignore the console's end sequence */
    const uint32_t t_done = time_us_32();

    if (st != RX_DONE)
    {
        switch (st)
        {
            case RX_BAD_START: m->stats.bad_start++;    break;
            case RX_OVERFLOW:  m->stats.rx_overflows++; break;
            case RX_OVERRUN:   m->stats.rx_overruns++;  break;
            case RX_TIMEOUT:   m->stats.rx_timeouts++;  break;
            default: break;
        }
        irq_on(m);
        wait_bus_neutral(m, m->cfg.rearm_us);   /* resynchronise on the next idle bus */
        return false;
    }

    m->stats.frames_rx++;
    debug_pin(m, true);

    const uint32_t t0 = time_us_32();
    size_t n = mpd_handle_frame(m->dev, m->rx_buf, mrx_length(&m->dec), m->tx_buf, sizeof(m->tx_buf));
    const uint32_t hu = time_us_32() - t0;
    m->stats.handler_us_last = hu;
    if (hu > m->stats.handler_us_max)
        m->stats.handler_us_max = hu;

    if (n == 0)
    {
        debug_pin(m, false);
        irq_on(m);                              /* not for us: the wait for the bus to go idle can be long */
        wait_bus_neutral(m, m->cfg.rearm_us);
        return false;
    }

    if (!wait_bus_neutral(m, m->cfg.neutral_us))
    {
        debug_pin(m, false);                    /* bus stuck: do not drive it */
        irq_on(m);
        return false;
    }

    tx_send(m, n, t_done);
    irq_on(m);                                  /* the reply is out and RX is already listening again */
    m->stats.frames_tx++;
    return true;
}

void maple_dev_run(maple_dev_t *m)
{
    for (;;)
        maple_dev_step(m);
}
