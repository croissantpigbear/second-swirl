/**
 * main.c
 *
 * Start-up and the main loop.
 *
 * Core 0 runs everything: Bluetooth (BTstack), the screen, the buttons, the battery and the receiver link. There are no
 * threads and no interrupts of our own: each part has a "task" function that does a little work and returns, and the loop
 * at the bottom calls them in turn. So a task must never wait for long, or the Bluetooth link suffers.
 * Core 1 idles, unless the firmware was built for a wired Dreamcast pad (DW_MAPLE_HOST), when it runs the Maple bus.
 *
 * Copyright (c) 2024 Colin Luoma
 */

#include <stdio.h>
#include <pico.h>
#include <stdlib.h>
#include <pico/cyw43_arch.h>
#include <pico/async_context_poll.h>
#include <pico/flash.h>
#include <pico/multicore.h>
#include <pico/stdio.h>

#include "pico/bootrom.h"
#include "boot_button.h"
#include "dw_button.h"
#include "maple.h"
#include "dw_bt_hid.h"
#include "dw_screen.h"
#include "dw_link.h"
#include "dw_battery.h"
#include "dw_config.h"

/* The Dreamcast pad wired to this unit, if any. On a normal mirror it only ever says "no pad". */
mp_dreamcast_t * mpb;
/* Set by core 1 once core 0 may pause it (needed for writing flash). */
volatile bool core1_ready = false;

/* Core 1 with a Dreamcast pad wired to the unit (DW_MAPLE_HOST builds only): polls the pad for ever. */
void maple_entry()
{
    // Enable core0 to lockout core1 while writing to flash
    flash_safe_execute_core_init();
    core1_ready = true;

    // Start Maple
    mp_dreamcast_init(mpb);
    mp_dreamcast_run(mpb);
}

#if !DW_MAPLE_HOST
// Core 1 on the screen unit: only there so core 0 can pause it while writing flash
static void core1_idle(void)
{
    flash_safe_execute_core_init();
    core1_ready = true;
    for (;;)
        __wfe();
}
#endif

/* Pressed = the pin reads low: the button connects it to GND, against the pull-up. */
static bool screen_btn_pressed(void) { return !gpio_get(DW_BUTTON_PIN); }

int main(void)
{
    // The screen button held for 5 s at power-on: restart as the "RP2350" USB drive for a firmware update (boot_button.h)
    gpio_init(DW_BUTTON_PIN);
    gpio_set_dir(DW_BUTTON_PIN, GPIO_IN);
    gpio_pull_up(DW_BUTTON_PIN);
    /* Let the pull-up lift the pin before it is read */
    sleep_ms(5);
    if (boot_button_choose(screen_btn_pressed, sleep_ms) == BOOT_UPDATE)
        rom_reset_usb_boot(0, 0);       // never returns

    stdio_init_all();
    printf("Starting Second Swirl mirror, version " DW_FW_VERSION ".\r\n");

#if DW_MAPLE_HOST
    // Start maple on core1 right away: a Dreamcast pad is wired to this unit
    mpb = malloc(sizeof(mp_dreamcast_t));
    multicore_reset_core1();
    multicore_launch_core1(maple_entry);
    while (!core1_ready) tight_loop_contents();
#else
    // Screen unit: no Dreamcast pad, so no Maple bus; mpb only reads "no pad". Core 1 still has to be started and
    // registered for flash lockout: flash_safe_execute() (BTstack's pairing keys, the saved receiver address) refuses to
    // write while the other core cannot be paused, so with core 1 never started nothing was ever saved.
    mpb = calloc(1, sizeof(mp_dreamcast_t));
    mpb->state = MP_DREAMCAST_STATE_INITIALIZING;
    (void)maple_entry;
    multicore_reset_core1();
    multicore_launch_core1(core1_idle);
    while (!core1_ready) tight_loop_contents();
#endif

    /* The "async context" is the to-do list shared by the wireless chip's driver and BTstack. The polled kind is used, so
     * their work happens only inside async_context_poll() in the loop below and can never interrupt the drawing code. */
    // Setup our context to use with btstack
    async_context_poll_t bt_context;
    async_context_poll_init_with_defaults(&bt_context);
    cyw43_arch_set_async_context(&bt_context.core);

    while (cyw43_arch_init() != 0) {
        printf("failed to initialise cyw43_arch\r\n");
        sleep_ms(100);
    }

#if DW_MAPLE_HOST
    while(mpb->state == MP_DREAMCAST_STATE_INITIALIZING) tight_loop_contents();
#endif

    // Run BTStack on core0
    dw_bt_init();

    // Controller screen (SSD1306 or ST7789, chosen at build time; nothing if neither)
    dw_screen_init();

    // Battery: a MAX17048 fuel gauge on GP26/GP27 if fitted, otherwise VSYS/VBUS (LiPo SHIM): the percentage on screen
    dw_battery_init();

    while(true)
    {
        // Continuously poll for work
        async_context_poll(&bt_context.core);
        dw_battery_task();          // reads the battery every 2 s
        dw_screen_task();
        dw_link_task();             // pings the receiver once a second (link latency on the screen)
    }
}
