// main.c: start-up. The receiver's two processor cores have separate jobs:
//
//   core 0   answers the Dreamcast. The console asks about 60 times a second and expects an answer within a fraction of a
//            millisecond, so this core does nothing else and never waits for anything (maple/maple.c).
//   core 1   everything slow: Bluetooth, the SD card, the screen, the button, the link to the mirror (bluetooth/bt.c).
//
// They share data through small lock-free hand-overs (maple/vmu_store.h explains the one for the saves).
#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/bootrom.h"
#include "controller.h"
#include "config.h"
#include "boot_button.h"
#include "config_store.h"
#include "maple/maple.h"
#include "maple/vmu.h"
#include "bluetooth/bt.h"
#include "storage/sd_card.h"
#include "display/oled.h"
#include "display/rx_screen.h"
#include "webconfig/webconfig.h"

// Pressed = low: the button connects the pin to GND, against the pull-up
static bool mode_btn_pressed(void) { return !gpio_get(PIN_MODE_BTN); }

int main(void) {
    stdio_init_all();
    sleep_ms(200); // Let USB/UART settle

    // ── Config mode detection ─────────────────────────────────────────────────
    // Hold PIN_MODE_BTN (GPIO 22) low while powering on: let go within 5 s for the
    // Wi-Fi settings page, keep holding for the USB update drive (boot_button.h).
    // Internal pull-up is enabled; idle = HIGH.
    gpio_init(PIN_MODE_BTN);
    gpio_set_dir(PIN_MODE_BTN, GPIO_IN);
    gpio_pull_up(PIN_MODE_BTN);
    sleep_ms(50);  // debounce

    boot_choice_t choice = boot_button_choose(mode_btn_pressed, sleep_ms);
    if (choice == BOOT_UPDATE)
        rom_reset_usb_boot(0, 0);   // restarts as the "RP2350" drive; never returns
    if (choice == BOOT_SETTINGS) {
        // Config mode — mount SD so we can list game saves; never returns.
        bool sd_ok = sd_init();
        config_store_load();
        webconfig_run(sd_ok);
    }

    // ── Normal boot ───────────────────────────────────────────────────────────
    printf("\n\nSecond Swirl receiver, version " BT2MAPLE_VERSION_STRING "\n");
    printf("[main] Core 0 starting\n");

    config_store_load();

    // ── 1. Controller state (shared between cores via spinlock) ──────────────
    controller_state_init();
    controller_set_mode((ctrl_mode_t)config_global()->default_ctrl_mode);   // the settings page's "Default mode"

    // ── 2. Maple bus PIO + VMU init ──────────────────────────────────────────
    // maple_init() calls vmu_init() internally.
    maple_init();
#if !RX_DISPLAY_ST7789
    oled_init();                // the ST7789 build starts its screen from core 1's service loop instead
#endif
    rx_screen_show_version(BT2MAPLE_VERSION_STRING);   // for the first seconds, on either screen

    // ── 3. SD card (optional — VMU works from RAM if absent) ─────────────────
    bool sd_ok = sd_init();
    vmu_sd_attach(sd_ok);   // loads VMU image from SD if available

    // ── 4. Bluetooth on Core 1 ───────────────────────────────────────────────
    // bt_init() never returns — it calls btstack_run_loop_execute().
    // Core 1 handles all BT/Bluepad32 work; Core 0 stays in the Maple loop.
    printf("[main] launching BT on Core 1\n");
    multicore_launch_core1(bt_init);

    // ── 5. Maple bus tight-poll loop on Core 0 (never returns) ───────────────
    printf("[main] entering Maple run loop on Core 0\n");
    maple_run();
}
