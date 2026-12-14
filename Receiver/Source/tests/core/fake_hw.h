/* Test-side view of the fake hardware. */
#ifndef FAKE_HW_H
#define FAKE_HW_H
#include <stdint.h>
#include <stddef.h>

typedef enum {
    EV_RX_ARM,          /* RX state machine enabled */
    EV_RX_STOP,         /* RX state machine disabled */
    EV_TX_PINS_HIGH,    /* both lines driven high (output value) */
    EV_TX_DIR_OUT,      /* outputs enabled */
    EV_TX_ENABLE,       /* TX state machine enabled */
    EV_TX_FIRST_BYTE,
    EV_TX_DIR_IN,       /* outputs released (high-Z) */
    EV_TX_DISABLE
} fake_event_t;

#define FAKE_MAX_EVENTS 4096
extern fake_event_t fake_events[FAKE_MAX_EVENTS];
extern size_t       fake_event_count;

extern uint32_t fake_now_us;
extern uint32_t fake_deadline_us;          /* if non-zero, a loop still polling the clock past this aborts the test */

/* Words that the simulated console "sends" the next time the RX state machine is enabled */
void fake_console_send_words(const uint32_t *words, size_t n);

/* Bus: number of gpio_get_all() polls that report "not idle" before the bus goes idle */
extern uint32_t fake_bus_low_polls;
extern uint32_t fake_bus_high_since;       /* time the bus was first seen idle */
extern uint32_t fake_tx_first_byte_us;

/* Bytes the responder pushed into the TX FIFO */
#define FAKE_TX_CAP 4096
extern uint8_t fake_tx_bytes[FAKE_TX_CAP];
extern size_t  fake_tx_count;
extern int     fake_tx_bad_word;           /* a FIFO word that was not byte<<24 */

/* Make the next RX arm come up with the sticky overrun flag set (simulates a FIFO overflow) */
extern int fake_overrun_on_next_arm;

void fake_reset(void);
#endif
