/* test_sd_poll.c: src/storage/sd_card.c noticing the card come and go. The card library is a stand-in (sdlib/). */
#include <stdio.h>
#include <string.h>
#include "../src/storage/sd_card.h"
#include "sdlib/ff.h"
#include "sdlib/sd_driver/sd_card.h"

sd_card_t *sd_get_by_num(size_t n);
static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static int card;                /* 0 = none, else its serial number */
static bool usable = true;
static int asked, mounts;
static bool test_com(sd_card_t *c) { (void)c; asked++; return card != 0; }
bool sd_init_driver(void) { sd_get_by_num(0)->sd_test_com = test_com; return true; }
FRESULT f_mount(FATFS *fs, const char *p, unsigned char now)
{
    (void)fs; (void)p; (void)now;
    mounts++;
    if (!card || !usable) return 1;
    memset(sd_get_by_num(0)->state.CID, card, sizeof(CID_t));
    return FR_OK;
}
FRESULT f_stat(const char *p, FILINFO *i) { (void)p; (void)i; return 1; }

static uint32_t now = 100;
/* call it as core 1 does for `ms`; the last thing that happened, and how many things did */
static int events;
static sd_event_t run(int ms)
{
    sd_event_t last = SD_EV_NONE;
    events = 0;
    for (int t = 0; t < ms; t += 20) { now += 20; sd_event_t e = sd_poll(now); if (e != SD_EV_NONE) { last = e; events++; } }
    return last;
}

int main(void)
{
    CHECK(!sd_init());                                          /* powered on without a card */
    mounts = 0;
    CHECK(run(20000) == SD_EV_NONE && asked >= 9 && asked <= 11 && mounts == 0);    /* asking is all it does */
    card = 7;
    CHECK(run(2100) == SD_EV_NEW && events == 1);
    CHECK(run(10000) == SD_EV_NONE);
    card = 0; CHECK(run(2100) == SD_EV_GONE && events == 1);
    CHECK(run(5000) == SD_EV_NONE);
    card = 7; CHECK(run(2100) == SD_EV_BACK && events == 1);
    card = 0; CHECK(run(2100) == SD_EV_GONE);
    card = 9; CHECK(run(2100) == SD_EV_NEW);
    card = 0; run(2100);
    usable = false; card = 9; mounts = 0;                       /* answers, but no file system we can use: tried less often */
    CHECK(run(30000) == SD_EV_NONE && mounts >= 3 && mounts <= 4);
    usable = true; CHECK(run(10100) == SD_EV_BACK);
    now = 0x70000000u; run(20); now = 0xE0000000u; run(20); now = 0xFFFFF000u; run(20);
    CHECK(run(12000) == SD_EV_NONE);                            /* across the wrap of the clock after 49 days */
    card = 0; CHECK(run(2100) == SD_EV_GONE);
    printf("test_sd_poll: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
