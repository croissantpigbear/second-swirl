#pragma once
/* The screen button (o, GP6) at power-on:
 *   not pressed, or let go within 5 s     start as normal
 *   held for 5 s                          update mode: the same USB drive as holding BOOTSEL, without opening the case
 * Plain logic with no hardware in it, so the tests can run it (tests/test_boot_button.c). */
#include <stdbool.h>
#include <stdint.h>

#define BOOT_BTN_UPDATE_MS   5000u
#define BOOT_BTN_POLL_MS     10u
#define BOOT_BTN_RELEASE_MS  50u        /* released this long before it counts: contact bounce isn't letting go */

/* BOOT_NORMAL: not pressed at power-on. BOOT_LET_GO: pressed, but released in time (the mirror treats it as normal; the
 * receiver has the same code and opens its Wi-Fi settings). BOOT_UPDATE: held to the end. */
typedef enum { BOOT_NORMAL, BOOT_LET_GO, BOOT_UPDATE } boot_choice_t;

/* `pressed` reads the button and `wait_ms` sleeps; the tests pass fakes for both. Returns as soon as the answer is known,
 * so a normal start is not delayed. */
static inline boot_choice_t boot_button_choose(bool (*pressed)(void), void (*wait_ms)(uint32_t ms))
{
    if (!pressed())
        return BOOT_NORMAL;
    uint32_t up = 0;                    /* how long it has been released, in ms */
    for (uint32_t t = 0; t < BOOT_BTN_UPDATE_MS; t += BOOT_BTN_POLL_MS)
    {
        wait_ms(BOOT_BTN_POLL_MS);
        up = pressed() ? 0 : up + BOOT_BTN_POLL_MS;
        if (up >= BOOT_BTN_RELEASE_MS)
            return BOOT_LET_GO;
    }
    return up ? BOOT_LET_GO : BOOT_UPDATE;      /* released in the last few ms: not an update */
}
