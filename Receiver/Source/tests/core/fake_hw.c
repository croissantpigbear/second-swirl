/* Fake PIO / GPIO / time for host-side tests of maple_dev.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "maple_rx.pio.h"
#include "maple_tx.pio.h"
#include "fake_hw.h"

pio_hw_t fake_pio0_hw, fake_pio1_hw;

fake_event_t fake_events[FAKE_MAX_EVENTS];
size_t fake_event_count;
uint32_t fake_now_us;
uint32_t fake_deadline_us;
uint32_t fake_bus_low_polls;
uint32_t fake_bus_high_since;
uint32_t fake_tx_first_byte_us;
uint8_t fake_tx_bytes[FAKE_TX_CAP];
size_t fake_tx_count;
int fake_tx_bad_word;

#define RXQ_CAP 70000
static uint32_t rxq[RXQ_CAP];
static size_t rxq_head, rxq_tail;
static uint32_t script[RXQ_CAP];
static size_t script_len;
static bool bus_was_low = true;
static unsigned long fifo_polls;      /* polls of an empty RX FIFO since the last arm (runaway guard) */

static void ev(fake_event_t e)
{
    if (fake_event_count < FAKE_MAX_EVENTS)
        fake_events[fake_event_count++] = e;
}

void fake_reset(void)
{
    fake_pio0_hw.fdebug = 0;
    fake_pio1_hw.fdebug = 0;
    fake_overrun_on_next_arm = 0;
    fake_deadline_us = 0;
    fake_event_count = 0;
    fake_bus_low_polls = 0;
    fake_bus_high_since = 0;
    fake_tx_first_byte_us = 0;
    fake_tx_count = 0;
    fake_tx_bad_word = 0;
    rxq_head = rxq_tail = 0;
    script_len = 0;
    bus_was_low = true;
}

int fake_overrun_on_next_arm;
int fake_irq_off_depth, fake_irq_off_max;
static bool rx_enabled;     /* the RX state machine is running: a frame the console sends now is decoded at once */

void fake_console_send_words(const uint32_t *words, size_t n)
{
    if (rx_enabled)
    {
        for (size_t i = 0; i < n; i++)
            rxq[rxq_tail++ % RXQ_CAP] = words[i];
        fifo_polls = 0;
        if (fake_overrun_on_next_arm)
            fake_pio0_hw.fdebug = 1u << PIO_FDEBUG_RXSTALL_LSB;
        fake_overrun_on_next_arm = 0;
        return;
    }
    memcpy(script, words, n * sizeof(uint32_t));
    script_len = n;
}

/* ---- time ---- */
uint32_t time_us_32(void)
{
    if (fake_deadline_us && fake_now_us > fake_deadline_us)
    {
        fprintf(stderr, "fake_hw: runaway loop (the code under test never finished waiting)\n");
        printf("\n0 checks, 1 failures (runaway loop)\n");
        exit(2);
    }
    return fake_now_us++;
}

void tight_loop_contents(void)
{
    /* Pretend the TX state machine finished its end sequence */
    fake_pio1_hw.fdebug |= 1u << PIO_FDEBUG_TXSTALL_LSB;
}

uint32_t clock_get_hz(clock_handle_t c) { (void)c; return 150000000u; }

/* ---- gpio ---- */
void gpio_init(uint pin) { (void)pin; }
void gpio_set_dir(uint pin, bool out) { (void)pin; (void)out; }
void gpio_put(uint pin, bool v) { (void)pin; (void)v; }
void gpio_pull_up(uint pin) { (void)pin; }

uint32_t gpio_get_all(void)
{
    if (fake_bus_low_polls > 0)
    {
        fake_bus_low_polls--;
        bus_was_low = true;
        return 0;
    }
    if (bus_was_low)
    {
        bus_was_low = false;
        fake_bus_high_since = fake_now_us;
    }
    return 0xFFFFFFFFu;
}

/* ---- pio ---- */
static const uint16_t dummy_instr[1] = { 0 };
const pio_program_t maple_rx_program = { dummy_instr, 1, -1 };
const pio_program_t maple_tx_program = { dummy_instr, 1, -1 };

uint pio_add_program(PIO pio, const pio_program_t *p) { (void)pio; (void)p; return 0; }
int fake_claims;
void pio_sm_claim(PIO pio, uint sm) { (void)pio; (void)sm; fake_claims++; }
void maple_rx_program_init(PIO pio, uint sm, uint offset, uint pin, float div)
{ (void)pio; (void)sm; (void)offset; (void)pin; (void)div; }
void maple_tx_program_init(PIO pio, uint sm, uint offset, uint pin, float div)
{ (void)pio; (void)sm; (void)offset; (void)pin; (void)div; }

void pio_sm_set_enabled(PIO pio, uint sm, bool en)
{
    (void)sm;
    if (pio == pio0)
    {
        ev(en ? EV_RX_ARM : EV_RX_STOP);
        rx_enabled = en;
        if (en)
        {
            fifo_polls = 0;
            /* The driver writes fdebug to clear the flag (write-1-to-clear on real hardware); emulate it here */
            fake_pio0_hw.fdebug = fake_overrun_on_next_arm ? (1u << PIO_FDEBUG_RXSTALL_LSB) : 0;
            fake_overrun_on_next_arm = 0;
        }
        if (en && script_len)
        {
            for (size_t i = 0; i < script_len; i++)
                rxq[rxq_tail++ % RXQ_CAP] = script[i];
            script_len = 0;
        }
    }
    else
    {
        ev(en ? EV_TX_ENABLE : EV_TX_DISABLE);
    }
}

void pio_sm_restart(PIO pio, uint sm) { (void)pio; (void)sm; }

void pio_sm_clear_fifos(PIO pio, uint sm)
{
    (void)sm;
    if (pio == pio0)
        rxq_head = rxq_tail = 0;
}

void pio_sm_exec(PIO pio, uint sm, uint instr) { (void)pio; (void)sm; (void)instr; }
uint pio_encode_jmp(uint addr) { return addr; }

bool pio_sm_is_rx_fifo_empty(PIO pio, uint sm)
{
    (void)pio; (void)sm;
    bool empty = rxq_head == rxq_tail;
    if (empty && ++fifo_polls > 5000000UL)
    {
        fprintf(stderr, "fake_hw: runaway loop (polling an empty RX FIFO forever)\n");
        printf("\n0 checks, 1 failures (runaway loop)\n");
        exit(2);
    }
    return empty;
}

uint32_t pio_sm_get(PIO pio, uint sm)
{
    (void)pio; (void)sm;
    return rxq[rxq_head++ % RXQ_CAP];
}

void pio_sm_put_blocking(PIO pio, uint sm, uint32_t data)
{
    (void)pio; (void)sm;
    if (data & 0x00FFFFFFu)
        fake_tx_bad_word = 1;
    if (fake_tx_count == 0)
    {
        fake_tx_first_byte_us = fake_now_us;
        ev(EV_TX_FIRST_BYTE);
    }
    if (fake_tx_count < FAKE_TX_CAP)
        fake_tx_bytes[fake_tx_count++] = (uint8_t)(data >> 24);
}

bool pio_sm_is_tx_fifo_empty(PIO pio, uint sm) { (void)pio; (void)sm; return true; }

void pio_sm_set_pins_with_mask(PIO pio, uint sm, uint32_t vals, uint32_t mask)
{
    (void)pio; (void)sm;
    if (vals == mask)
        ev(EV_TX_PINS_HIGH);
}

void pio_sm_set_pindirs_with_mask(PIO pio, uint sm, uint32_t dirs, uint32_t mask)
{
    (void)pio; (void)sm; (void)mask;
    ev(dirs ? EV_TX_DIR_OUT : EV_TX_DIR_IN);
}
