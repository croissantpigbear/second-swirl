// controller.c: the shared controller state. See controller.h.
#include "controller.h"
#include "config.h"
#include "pico/stdlib.h"
#include <string.h>
#include <stdio.h>

volatile dc_controller_state_t g_controller_state;
spin_lock_t *g_controller_spinlock;
volatile uint8_t   g_rumble_intensity;
volatile ctrl_mode_t g_ctrl_mode;

// Rapid fire: when each held rapid-fire button was pressed. Whether it counts as pressed is worked out each time the console
// asks, so the rate doesn't depend on how often the pad reports (an Xbox pad says nothing while a button is simply held).
static uint16_t s_rapid_held;           // DC_BTN_* bits
static uint32_t s_rapid_half_ms = 50;   // pressed for this long, then released for as long
static uint32_t s_rapid_since_ms[16];

void controller_state_init(void) {
    g_controller_spinlock = spin_lock_init(CONTROLLER_SPINLOCK_ID);
    g_rumble_intensity = 0;
    g_ctrl_mode = CTRL_MODE_STANDARD;
    s_rapid_held = 0;

    dc_controller_state_t neutral = DC_STATE_NEUTRAL;
    memcpy((void *)&g_controller_state, &neutral, sizeof(neutral));
}

void controller_set_rapid_fire(uint16_t held, uint8_t hz) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    uint32_t saved = spin_lock_blocking(g_controller_spinlock);
    for (int b = 0; b < 16; b++)
        if ((held & ~s_rapid_held) & (1u << b)) s_rapid_since_ms[b] = now;      // starts with a press, at once
    s_rapid_held = held;
    s_rapid_half_ms = 500u / (hz < 1 ? 10u : hz > 30 ? 30u : hz);
    spin_unlock(g_controller_spinlock, saved);
}

void controller_state_update(const dc_controller_state_t *state) {
    uint32_t saved = spin_lock_blocking(g_controller_spinlock);
    memcpy((void *)&g_controller_state, state, sizeof(dc_controller_state_t));
    spin_unlock(g_controller_spinlock, saved);
}

void controller_state_read(dc_controller_state_t *dst) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    uint32_t saved = spin_lock_blocking(g_controller_spinlock);
    memcpy(dst, (const void *)&g_controller_state, sizeof(dc_controller_state_t));
    for (int b = 0; s_rapid_held >> b; b++)
        if ((s_rapid_held & (1u << b)) && (((now - s_rapid_since_ms[b]) / s_rapid_half_ms) & 1u))
            dst->buttons |= (uint16_t)(1u << b);                                // the "released" half
    spin_unlock(g_controller_spinlock, saved);
}

void controller_set_rumble(uint8_t intensity) {
    g_rumble_intensity = intensity;
}

void controller_set_mode(ctrl_mode_t mode) {
    if (mode >= CTRL_MODE_COUNT || mode == g_ctrl_mode) return;     // called with every report: only a change is news
    g_ctrl_mode = mode;
    printf("[ctrl] mode -> %u\n", (unsigned)mode);
}

ctrl_mode_t controller_get_mode(void) {
    return g_ctrl_mode;
}
