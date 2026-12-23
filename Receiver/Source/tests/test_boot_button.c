/* The GP22 button at power-on (src/boot_button.h): normal, settings or update mode. */
#include <stdio.h>
#include "../src/boot_button.h"
static uint32_t now, release_at, bounce_from, bounce_to; static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static bool pressed(void) { return now < release_at && !(now >= bounce_from && now < bounce_to); }
static void wait_ms(uint32_t ms) { now += ms; }
static boot_choice_t run(uint32_t rel, uint32_t b0, uint32_t b1)
{ now = 0; release_at = rel; bounce_from = b0; bounce_to = b1; return boot_button_choose(pressed, wait_ms); }
int main(void)
{
    CHECK(run(0, 0, 0) == BOOT_NORMAL && now == 0);                 /* no button: no delay at all */
    CHECK(run(100, 0, 0) == BOOT_SETTINGS && now < 200);            /* a quick hold: settings as soon as it's let go */
    CHECK(run(1000, 0, 0) == BOOT_SETTINGS && now < 1100);
    CHECK(run(4900, 0, 0) == BOOT_SETTINGS);
    CHECK(run(4990, 0, 0) == BOOT_SETTINGS);                        /* let go right at the end: not an update */
    CHECK(run(UINT32_MAX, 0, 0) == BOOT_UPDATE && now == 5000);     /* held on */
    CHECK(run(UINT32_MAX, 2000, 2030) == BOOT_UPDATE);              /* a 30 ms bounce in the middle isn't letting go */
    printf("test_boot_button: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
