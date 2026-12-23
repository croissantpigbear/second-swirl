/**
 * test_vmu_store.c
 *
 * Tests the cross-core storage logic. Two parts:
 *   1. deterministic: one thread plays both cores, with a fake clock, to pin down the rules (debounce, retry, late writes, GameID, ...)
 *   2. stress: a real "Maple" thread writes blocks and swaps images while a real "service" thread does slow card I/O and a third
 *      thread throws bank requests at it. Afterwards every file on the fake card must match a model of what the console wrote,
 *      with no torn blocks, and the Maple thread must never have touched the card.
 *
 * Build with AddressSanitizer/UBSan. Not ThreadSanitizer: the seqlock deliberately races on the image bytes and relies on the
 * counter to detect it (the standard seqlock pattern), which TSan reports by design.
 */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "vmu_store.h"
#include "vmu_format.h"

extern void (*vmu_store_hook_copy)(size_t offset);   /* test hooks, see vmu_store.c */
extern void (*vmu_store_hook_gameid)(void);

static int g_checks, g_fail, g_base;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)
static void section(const char *n) { printf("%s\n", n); g_base = g_fail; }

/* ------------------------------------------------------------ fake card and clock */

#define MAX_FILES 128
typedef struct { char name[VMU_STORE_NAME_MAX]; uint8_t *data; int saves; } file_t;
static file_t g_files[MAX_FILES];
static int g_nfiles;
static pthread_mutex_t g_fs_lock = PTHREAD_MUTEX_INITIALIZER;

static int g_fail_saves;            /* fail this many upcoming saves */
static int g_io_delay_us;           /* simulate a slow card */
static int g_load_calls, g_save_calls;
static pthread_t g_maple_tid;
static int g_maple_tid_set;
static int g_maple_sd_violations;
static int g_use_fake_clock = 1;
static uint32_t g_fake_now;
static int g_game_changed_calls;
static uint32_t g_game_changed_hash;
static int g_default_bank = -1;

static file_t *find_file(const char *name)
{
    for (int i = 0; i < g_nfiles; i++)
        if (strcmp(g_files[i].name, name) == 0) return &g_files[i];
    return NULL;
}

static void note_thread(void)
{
    if (g_maple_tid_set && pthread_equal(pthread_self(), g_maple_tid)) g_maple_sd_violations++;
}

static int g_unreadable;            /* files are there but reads fail */
static int sd_load(uint8_t *img, const char *name)
{
    note_thread();
    if (g_io_delay_us) usleep((useconds_t)g_io_delay_us);
    pthread_mutex_lock(&g_fs_lock);
    g_load_calls++;
    file_t *f = find_file(name);
    int bad = g_unreadable;
    if (f && !bad) memcpy(img, f->data, VMU_STORE_IMAGE_SIZE);
    pthread_mutex_unlock(&g_fs_lock);
    return !f ? VMU_STORE_LOAD_MISSING : bad ? VMU_STORE_LOAD_FAILED : VMU_STORE_LOAD_OK;
}

static bool sd_save(const uint8_t *img, const char *name)
{
    note_thread();
    if (g_io_delay_us) usleep((useconds_t)g_io_delay_us * 2);
    pthread_mutex_lock(&g_fs_lock);
    g_save_calls++;
    if (g_fail_saves > 0) { g_fail_saves--; pthread_mutex_unlock(&g_fs_lock); return false; }
    file_t *f = find_file(name);
    if (!f)
    {
        f = &g_files[g_nfiles++];
        snprintf(f->name, sizeof(f->name), "%s", name);
        f->data = malloc(VMU_STORE_IMAGE_SIZE);
    }
    memcpy(f->data, img, VMU_STORE_IMAGE_SIZE);
    f->saves++;
    pthread_mutex_unlock(&g_fs_lock);
    return true;
}

static uint32_t now_ms(void)
{
    if (g_use_fake_clock) return g_fake_now;
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

static int sd_exists(const char *name)
{
    return g_unreadable ? VMU_STORE_LOAD_FAILED : find_file(name) ? VMU_STORE_LOAD_OK : VMU_STORE_LOAD_MISSING;
}
static int default_bank(uint32_t h) { (void)h; return g_default_bank; }
static void game_changed(uint32_t h) { g_game_changed_calls++; g_game_changed_hash = h; }

static void reset_card(void)
{
    for (int i = 0; i < g_nfiles; i++) free(g_files[i].data);
    g_nfiles = 0; g_unreadable = 0; g_fail_saves = 0; g_io_delay_us = 0; g_load_calls = g_save_calls = 0;
    g_maple_tid_set = 0; g_maple_sd_violations = 0; g_game_changed_calls = 0; g_default_bank = -1;
}

static void put_file(const char *name, uint8_t fill)
{
    file_t *f = &g_files[g_nfiles++];
    snprintf(f->name, sizeof(f->name), "%s", name);
    f->data = malloc(VMU_STORE_IMAGE_SIZE);
    memset(f->data, fill, VMU_STORE_IMAGE_SIZE);
}

static uint8_t buf_a[VMU_STORE_IMAGE_SIZE], buf_b[VMU_STORE_IMAGE_SIZE];
static vmu_store_t S;
static const vmu_store_backend_t BE = { sd_load, sd_save, now_ms, default_bank, game_changed, NULL, sd_exists };

static void setup(bool maple_running, uint32_t idle, uint32_t max, uint32_t backoff)
{
    reset_card();
    g_use_fake_clock = 1; g_fake_now = 1000;
    vmu_store_policy_t pol = { idle, max, backoff };
    vmu_store_init(&S, &BE, &pol, buf_a, buf_b);
    vmu_store_set_maple_running(&S, maple_running);
}

/* the Maple core committing one block */
static void console_write(uint8_t *live, int block, uint8_t fill)
{
    vmu_store_commit_begin(&S);
    memset(live + block * VMU_STORE_BLOCK_SIZE, fill, VMU_STORE_BLOCK_SIZE);
    vmu_store_commit_end(&S);
}

static void tick(uint32_t ms) { g_fake_now += ms; vmu_store_service(&S); }

static int uniform(const uint8_t *p, size_t n) { for (size_t i = 1; i < n; i++) if (p[i] != p[0]) return 0; return 1; }

/* ------------------------------------------------------------ deterministic */

static void test_naming_and_hash(void)
{
    section("names and hash");
    CHECK_EQ(vmu_store_hash((const uint8_t *)"", 0), 0x811C9DC5u);           /* FNV-1a test vectors */
    CHECK_EQ(vmu_store_hash((const uint8_t *)"a", 1), 0xE40C292Cu);
    CHECK_EQ(vmu_store_hash((const uint8_t *)"foobar", 6), 0xBF9CF968u);
    char n[VMU_STORE_NAME_MAX];
    vmu_store_filename(0, 0, n, sizeof(n));          CHECK(strcmp(n, "vmu_a.bin") == 0);
    vmu_store_filename(0, 9, n, sizeof(n));          CHECK(strcmp(n, "vmu_j.bin") == 0);
    vmu_store_filename(0xA1B2C3D4u, 3, n, sizeof(n)); CHECK(strcmp(n, "A1B2C3D4.V3") == 0);
    vmu_store_filename(0x0000001Fu, 0, n, sizeof(n)); CHECK(strcmp(n, "0000001F.V0") == 0);
    /* 8.3 safe: 8 name characters, a dot, 2 extension characters */
    CHECK_EQ(strlen(n), 11);
}

static void test_attach_and_flush_policy(void)
{
    section("attach, debounce, max delay");
    setup(false, 2000, 10000, 5000);
    put_file("vmu_a.bin", 0x5A);
    vmu_store_attach_sd(&S, true);                      /* console not polling yet: loaded straight into the live image */
    CHECK(vmu_store_live(&S)[0] == 0x5A && vmu_store_live(&S)[VMU_STORE_IMAGE_SIZE - 1] == 0x5A);
    CHECK_EQ(g_save_calls, 0);

    vmu_store_set_maple_running(&S, true);
    uint8_t *live = vmu_store_live(&S);
    tick(20);
    CHECK_EQ(g_save_calls, 0);                           /* nothing dirty: nothing saved */

    console_write(live, 7, 0xC1);
    CHECK(vmu_store_status(&S).dirty);
    tick(1000); CHECK_EQ(g_save_calls, 0);               /* not idle long enough */
    console_write(live, 8, 0xC2);                        /* another write restarts the idle timer */
    tick(1500); CHECK_EQ(g_save_calls, 0);
    tick(600);  CHECK_EQ(g_save_calls, 1);               /* 2.1 s since the last write: saved */
    CHECK(!vmu_store_status(&S).dirty);
    file_t *f = find_file("vmu_a.bin");
    CHECK(f && f->data[7 * 512] == 0xC1 && f->data[8 * 512] == 0xC2 && f->data[0] == 0x5A);
    tick(5000); CHECK_EQ(g_save_calls, 1);               /* clean again: no repeat saves */
    CHECK(vmu_store_status(&S).saved_known);

    /* a game that writes constantly never goes idle, so the maximum delay forces a save */
    int before = g_save_calls;
    for (int i = 0; i < 30 && g_save_calls == before; i++) { console_write(live, i % 16, (uint8_t)(0x10 + i)); tick(500); }
    CHECK_EQ(g_save_calls, before + 1);
    CHECK(g_fake_now - 0 > 0);
}

static void test_save_failure(void)
{
    section("a failing card never loses data");
    setup(true, 100, 1000, 500);
    put_file("vmu_a.bin", 0x5A);
    vmu_store_attach_sd(&S, true);
    uint8_t *live = vmu_store_live(&S);
    tick(10);
    /* attach after the console started: reload goes through the swap */
    uint8_t *nl = vmu_store_poll_swap(&S, false);
    CHECK(nl != NULL);
    live = vmu_store_live(&S);
    tick(10);                                            /* adopts the swap */
    console_write(live, 3, 0x77);
    g_fail_saves = 2;
    tick(200);                                           /* first attempt fails */
    vmu_store_status_t st = vmu_store_status(&S);
    CHECK(st.sd_error && st.dirty && st.failures == 1);
    int calls = g_save_calls;
    tick(100); CHECK_EQ(g_save_calls, calls);            /* backing off */
    tick(500); CHECK_EQ(g_save_calls, calls + 1);        /* second attempt, fails */
    CHECK(vmu_store_status(&S).dirty);
    tick(600);                                           /* third attempt succeeds */
    st = vmu_store_status(&S);
    CHECK(!st.sd_error && !st.dirty);
    file_t *f = find_file("vmu_a.bin");
    CHECK(f && f->data[3 * 512] == 0x77);
}

/* A bank that has saves but can't be read must never be saved over (it used to be shown as empty and then written back empty) */
static void test_unreadable_bank(void)
{
    section("a bank that can't be read is shown as an error, never saved over, and read again when the card recovers");
    /* at start-up */
    setup(false, 100, 1000, 500);
    put_file("vmu_a.bin", 0x5A); put_file("vmu_b.bin", 0x6B);
    g_unreadable = 1;
    vmu_store_attach_sd(&S, true);
    CHECK(vmu_store_status(&S).sd_error);
    vmu_store_set_maple_running(&S, true);
    console_write(vmu_store_live(&S), 3, 0x11);                                 /* a game saves to the empty VMU it was shown */
    for (int i = 0; i < 100; i++) { tick(200); vmu_store_poll_swap(&S, false); }
    CHECK_EQ(g_save_calls, 0);
    CHECK(find_file("vmu_a.bin")->data[3 * 512] == 0x5A && uniform(find_file("vmu_a.bin")->data, VMU_STORE_IMAGE_SIZE));
    CHECK(vmu_store_status(&S).sd_error);

    /* leaving that bank doesn't write it either, and the next one (readable again) works normally */
    g_unreadable = 0;
    vmu_store_request_bank(&S, 1);
    for (int i = 0; i < 20; i++) { tick(20); vmu_store_poll_swap(&S, false); }
    CHECK_EQ(vmu_store_status(&S).bank, 1);
    CHECK(!vmu_store_status(&S).sd_error && vmu_store_live(&S)[0] == 0x6B);
    CHECK(uniform(find_file("vmu_a.bin")->data, VMU_STORE_IMAGE_SIZE));
    console_write(vmu_store_live(&S), 5, 0x22);
    for (int i = 0; i < 20; i++) { tick(100); vmu_store_poll_swap(&S, false); }
    CHECK(find_file("vmu_b.bin")->data[5 * 512] == 0x22);

    /* a bank found unreadable while playing, nothing written to it: it comes back by itself once the card reads again */
    g_unreadable = 1;
    vmu_store_request_bank(&S, 0);
    for (int i = 0; i < 100; i++) { tick(100); vmu_store_poll_swap(&S, false); }
    CHECK(vmu_store_status(&S).sd_error && vmu_store_status(&S).bank == 0 && vmu_store_live(&S)[0] != 0x5A);
    g_unreadable = 0;
    for (int i = 0; i < 20; i++) { tick(100); vmu_store_poll_swap(&S, false); }
    CHECK(!vmu_store_status(&S).sd_error && vmu_store_live(&S)[0] == 0x5A);
    console_write(vmu_store_live(&S), 7, 0x33);
    for (int i = 0; i < 20; i++) { tick(100); vmu_store_poll_swap(&S, false); }
    CHECK(find_file("vmu_a.bin")->data[7 * 512] == 0x33 && find_file("vmu_a.bin")->data[8 * 512] == 0x5A);
}

/* let both cores run for a while */
static void run(int ms) { for (int t = 0; t < ms; t += 20) { tick(20); vmu_store_poll_swap(&S, false); } }
static bool file_is(const char *n, int block, uint8_t v) { file_t *f = find_file(n); return f && f->data[block * 512] == v; }

static void test_card_comes_late(void)
{
    section("a card put in while playing: its saves appear; saves made before it are kept too, and nothing on it is overwritten");
    /* nothing written yet: the bank is simply loaded */
    setup(true, 100, 1000, 500);
    vmu_store_attach_sd(&S, false);
    run(200);
    put_file("vmu_a.bin", 0x5A);
    vmu_store_attach_sd(&S, true); run(200);
    CHECK(vmu_store_live(&S)[0] == 0x5A && vmu_store_status(&S).sd_available && !vmu_store_status(&S).busy);
    CHECK_EQ(g_save_calls, 0);

    /* saved already, an empty card: it goes where it belongs */
    setup(true, 100, 1000, 500);
    console_write(vmu_store_live(&S), 3, 0x31); run(300);
    vmu_store_attach_sd(&S, true); run(400);
    CHECK(file_is("vmu_a.bin", 3, 0x31) && vmu_store_status(&S).bank == 0 && !vmu_store_status(&S).dirty);

    /* saved already, and the card has this bank and the next: the first free one */
    setup(true, 100, 1000, 500);
    put_file("vmu_a.bin", 0x5A); put_file("vmu_b.bin", 0x6B);
    uint8_t *live = vmu_store_live(&S);
    console_write(live, 3, 0x32); run(300);
    vmu_store_attach_sd(&S, true); run(400);
    CHECK(vmu_store_live(&S) == live && vmu_store_status(&S).bank == 2);            /* nothing changes under the game */
    CHECK(file_is("vmu_c.bin", 3, 0x32) && !vmu_store_status(&S).dirty && !vmu_store_status(&S).sd_error);
    CHECK(uniform(find_file("vmu_a.bin")->data, VMU_STORE_IMAGE_SIZE) && uniform(find_file("vmu_b.bin")->data, VMU_STORE_IMAGE_SIZE));
    console_write(live, 4, 0x44); run(400);
    CHECK(file_is("vmu_c.bin", 4, 0x44) && g_nfiles == 3);
    vmu_store_request_bank(&S, 0); run(200);
    CHECK(vmu_store_live(&S)[0] == 0x5A);                                          /* and the card's own are a press away */

    /* the same, asking for another bank at the same moment */
    setup(true, 100, 1000, 500);
    put_file("vmu_a.bin", 0x5A); put_file("vmu_b.bin", 0x6B);
    console_write(vmu_store_live(&S), 3, 0x33);
    vmu_store_attach_sd(&S, true); vmu_store_request_bank(&S, 1); run(600);
    CHECK(vmu_store_status(&S).bank == 1 && vmu_store_live(&S)[0] == 0x6B && file_is("vmu_c.bin", 3, 0x33));

    /* all ten banks in use: an error, nothing overwritten, and it can still be left */
    setup(true, 100, 1000, 500);
    char n[VMU_STORE_NAME_MAX];
    for (int b = 0; b < 10; b++) { vmu_store_filename(0, (uint8_t)b, n, sizeof(n)); put_file(n, (uint8_t)(0x50 + b)); }
    console_write(vmu_store_live(&S), 3, 0x34);
    vmu_store_attach_sd(&S, true); run(3000);
    CHECK(vmu_store_status(&S).sd_error && vmu_store_status(&S).dirty && g_save_calls == 0);
    vmu_store_request_bank(&S, 4); run(2000);
    CHECK(vmu_store_status(&S).bank == 4 && vmu_store_live(&S)[0] == 0x54 && g_save_calls == 0 && !vmu_store_status(&S).busy);
    console_write(vmu_store_live(&S), 3, 0x35); run(1000);
    CHECK(file_is("vmu_e.bin", 3, 0x35) && !vmu_store_status(&S).sd_error);

    /* the console writes while the card's image is waiting to be taken: what it wrote is kept */
    setup(true, 100, 1000, 500);
    put_file("vmu_a.bin", 0x5A);
    live = vmu_store_live(&S);
    vmu_store_attach_sd(&S, true); tick(20);
    CHECK(vmu_store_status(&S).switching);
    console_write(live, 3, 0x36);
    CHECK(vmu_store_poll_swap(&S, false) == NULL && vmu_store_live(&S) == live);
    run(600);
    CHECK(file_is("vmu_b.bin", 3, 0x36) && vmu_store_status(&S).bank == 1 && uniform(find_file("vmu_a.bin")->data, VMU_STORE_IMAGE_SIZE));
}

static void test_card_drops_out(void)
{
    section("the card comes loose and is put back: what was waiting is saved then, to the bank it belongs to");
    setup(false, 100, 1000, 500);
    put_file("vmu_a.bin", 0x5A); put_file("vmu_b.bin", 0x6B);
    vmu_store_attach_sd(&S, true); vmu_store_set_maple_running(&S, true);
    uint8_t *live = vmu_store_live(&S);
    run(100);
    int saves = g_save_calls, loads = g_load_calls;
    vmu_store_attach_sd(&S, false); run(500);
    CHECK(!vmu_store_status(&S).sd_available);
    vmu_store_card_back(&S); run(500);                                            /* nothing changed: the console notices nothing */
    CHECK(vmu_store_live(&S) == live && g_save_calls == saves && g_load_calls == loads + 1 && !vmu_store_status(&S).busy);

    vmu_store_attach_sd(&S, false);
    console_write(live, 3, 0x41); run(2000);
    vmu_store_request_bank(&S, 1); run(500);
    CHECK(vmu_store_status(&S).bank == 0 && g_save_calls == saves);               /* not left with changes only we have */
    vmu_store_card_back(&S); run(1000);
    CHECK(file_is("vmu_a.bin", 3, 0x41) && file_is("vmu_a.bin", 4, 0x5A) && g_nfiles == 2);
    CHECK(vmu_store_status(&S).bank == 1 && vmu_store_live(&S)[0] == 0x6B);

    /* it goes just as the old bank is about to be saved */
    live = vmu_store_live(&S);
    console_write(live, 5, 0x42);
    vmu_store_request_bank(&S, 0); tick(20); vmu_store_poll_swap(&S, false);
    vmu_store_attach_sd(&S, false); run(2000);
    CHECK(!file_is("vmu_b.bin", 5, 0x42));
    vmu_store_card_back(&S); run(1000);
    CHECK(file_is("vmu_b.bin", 5, 0x42) && g_nfiles == 2 && !vmu_store_status(&S).busy);

    /* a file changed on a computer meanwhile (a backup put back) is what counts if nothing was written here */
    vmu_store_attach_sd(&S, false); run(100);
    memset(find_file("vmu_a.bin")->data, 0x77, VMU_STORE_IMAGE_SIZE);
    vmu_store_card_back(&S); run(500);
    CHECK(vmu_store_live(&S)[0] == 0x77);
    /* if it can't be read just then, we keep what we have, don't save over it, and try again */
    vmu_store_attach_sd(&S, false); run(100);
    memset(find_file("vmu_a.bin")->data, 0x78, VMU_STORE_IMAGE_SIZE);
    g_unreadable = 1; vmu_store_card_back(&S); run(300);
    CHECK(vmu_store_live(&S)[0] == 0x77 && vmu_store_status(&S).sd_error);
    g_unreadable = 0; run(1500);
    CHECK(vmu_store_live(&S)[0] == 0x78 && !vmu_store_status(&S).sd_error);

    /* another card, with changes waiting for the first one: they get a bank of their own on it */
    vmu_store_attach_sd(&S, false);
    console_write(vmu_store_live(&S), 6, 0x43); run(300);
    vmu_store_attach_sd(&S, true); run(600);
    CHECK(file_is("vmu_c.bin", 6, 0x43) && file_is("vmu_a.bin", 6, 0x78) && file_is("vmu_b.bin", 6, 0x6B));
}

static void test_bank_switch_keeps_late_writes(void)
{
    section("bank switch: nothing written before the swap is lost, including writes after it was prepared");
    setup(true, 100, 1000, 500);
    vmu_store_attach_sd(&S, true);
    tick(5);
    vmu_store_poll_swap(&S, false); tick(5);             /* complete the start-up reload */
    uint8_t *live = vmu_store_live(&S);

    console_write(live, 1, 0xA1);
    console_write(live, 2, 0xA2);
    vmu_store_request_bank(&S, 3);
    tick(1);                                             /* service loads bank 3 and posts the swap */
    CHECK(vmu_store_status(&S).switching);
    CHECK(vmu_store_live(&S) == live);                   /* still the old image: the Maple core has not swapped */
    CHECK_EQ(vmu_store_status(&S).bank, 0);

    console_write(live, 5, 0xA5);                        /* a LATE write, after the new image was prepared */
    CHECK(vmu_store_poll_swap(&S, true) == NULL);        /* mid-write: must not swap */
    CHECK(vmu_store_live(&S) == live);
    uint8_t *nl = vmu_store_poll_swap(&S, false);
    CHECK(nl != NULL && nl != live);
    CHECK_EQ(vmu_store_status(&S).bank, 3);
    CHECK(nl[1 * 512] == 0xFF);                          /* bank 3 is blank */
    CHECK_EQ(g_maple_sd_violations, 0);

    tick(1);                                             /* adopts the swap, starts saving the old bank */
    tick(1);
    file_t *f = find_file("vmu_a.bin");
    CHECK(f != NULL);
    CHECK(f && f->data[1 * 512] == 0xA1 && f->data[2 * 512] == 0xA2 && f->data[5 * 512] == 0xA5);   /* including the late write */

    /* write in bank 3, go back to bank 0: both are intact */
    console_write(nl, 9, 0xB9);
    vmu_store_request_bank(&S, 0);
    tick(1); live = nl; nl = vmu_store_poll_swap(&S, false);
    CHECK(nl != NULL);
    CHECK(nl[1 * 512] == 0xA1 && nl[5 * 512] == 0xA5 && nl[2 * 512] == 0xA2);
    tick(1); tick(1);
    f = find_file("vmu_d.bin");
    CHECK(f && f->data[9 * 512] == 0xB9);
}

static void test_game_id(void)
{
    section("GameID: each game gets its own banks, config default bank, no import from shared buckets");
    setup(true, 100, 1000, 500);
    vmu_store_attach_sd(&S, true);
    tick(5); vmu_store_poll_swap(&S, false); tick(5);
    uint8_t *live = vmu_store_live(&S);

    uint8_t id1[12] = "GAME-ONE", id2[12] = "GAME-TWO";
    uint32_t h1 = vmu_store_hash(id1, 12), h2 = vmu_store_hash(id2, 12);
    CHECK(h1 != h2);

    vmu_store_note_game_id(&S, id1, 12);
    tick(1);
    CHECK_EQ(g_game_changed_calls, 1);                   /* announced at once, before any card access (button remaps) */
    CHECK_EQ(g_game_changed_hash, h1);
    live = vmu_store_poll_swap(&S, false); CHECK(live != NULL);
    tick(1);
    uint32_t gh; uint8_t gb; vmu_store_get_live(&S, &gh, &gb);
    CHECK(gh == h1 && gb == 0);
    console_write(live, 4, 0xD4);
    tick(150);

    char name[VMU_STORE_NAME_MAX];
    vmu_store_filename(h1, 0, name, sizeof(name));
    file_t *f = find_file(name);
    CHECK(f && f->data[4 * 512] == 0xD4);

    /* the same GameID again does nothing */
    int calls = g_load_calls;
    vmu_store_note_game_id(&S, id1, 12);
    tick(1);
    CHECK(vmu_store_poll_swap(&S, false) == NULL);
    CHECK_EQ(g_load_calls, calls);

    /* a different game: separate files; the first game's data stays put */
    vmu_store_note_game_id(&S, id2, 12);
    tick(1); live = vmu_store_poll_swap(&S, false); tick(1);
    CHECK(live && live[4 * 512] == 0xFF);
    console_write(live, 4, 0xE4);
    vmu_store_request_bank(&S, 6);                       /* a bank within game two */
    tick(150); live = vmu_store_poll_swap(&S, false); tick(1); tick(1);
    vmu_store_filename(h2, 0, name, sizeof(name)); f = find_file(name);
    CHECK(f && f->data[4 * 512] == 0xE4);
    vmu_store_filename(h1, 0, name, sizeof(name)); f = find_file(name);
    CHECK(f && f->data[4 * 512] == 0xD4);
    vmu_store_get_live(&S, &gh, &gb);
    CHECK(gh == h2 && gb == 6);

    /* configured starting bank */
    g_default_bank = 4;
    uint8_t id3[12] = "GAME-THREE";
    vmu_store_note_game_id(&S, id3, 12);
    tick(1); live = vmu_store_poll_swap(&S, false); tick(1);
    vmu_store_get_live(&S, &gh, &gb);
    CHECK(gh == vmu_store_hash(id3, 12) && gb == 4);

    /* no import from the old shared buckets: a new game's bank 0 starts empty (formatted, nothing saved) even if its old
     * bucket holds saves */
    g_default_bank = -1;
    uint8_t id4[12] = "GAME-FOUR";
    uint32_t h4 = vmu_store_hash(id4, 12);
    char legacy[VMU_STORE_NAME_MAX];
    vmu_store_filename(0, (uint8_t)(h4 % 10), legacy, sizeof(legacy));
    put_file(legacy, 0x3C);
    vmu_store_note_game_id(&S, id4, 12);
    tick(1); live = vmu_store_poll_swap(&S, false); tick(1);
    CHECK(live && live[100] == 0xFF && vmu_is_formatted(live));
    CHECK(find_file(legacy)->data[0] == 0x3C);           /* and the old file is left alone */
}

static void test_no_card_and_torn_snapshot(void)
{
    section("no card, and a snapshot is never taken mid-write");
    setup(true, 100, 1000, 500);
    uint8_t *live = vmu_store_live(&S);
    console_write(live, 2, 0x22);
    tick(500);
    CHECK_EQ(g_save_calls, 0);                           /* no card: RAM only, no I/O at all */
    CHECK_EQ(g_load_calls, 0);
    vmu_store_request_bank(&S, 2);
    tick(1);
    uint8_t *nl = vmu_store_poll_swap(&S, false);
    CHECK(nl != NULL && nl[2 * 512] == 0xFF);            /* a blank RAM bank */
    CHECK_EQ(g_save_calls + g_load_calls, 0);
    tick(1); tick(1); CHECK(!vmu_store_status(&S).busy);

    /* a block copy "in progress" (counter odd): the flush must not save a half-written image */
    setup(true, 100, 1000, 500);
    vmu_store_attach_sd(&S, true); tick(5); vmu_store_poll_swap(&S, false); tick(5);
    live = vmu_store_live(&S);
    console_write(live, 1, 0x11);
    vmu_store_commit_begin(&S);                          /* ...and never finishes during this test step */
    int saves = g_save_calls;
    tick(500);
    CHECK_EQ(g_save_calls, saves);
    CHECK(vmu_store_status(&S).dirty);                   /* still dirty, retried later */
    vmu_store_commit_end(&S);
    tick(500);
    CHECK_EQ(g_save_calls, saves + 1);
}


/* A console write that lands in the MIDDLE of a snapshot must never reach the card as a half-old, half-new block. */
static int g_hook_armed;
static uint8_t *g_hook_live;
static void hook_copy(size_t off)
{
    if (!g_hook_armed) return;
    if (off == 0)                                   /* after the first 256 bytes of block 0 have been copied (old data) */
    {
        vmu_store_commit_begin(&S);
        memset(g_hook_live, 0xEE, VMU_STORE_BLOCK_SIZE);   /* the whole block changes while we are partway through it */
    }
    else if (off == 4096)                           /* the write finishes a little later */
    {
        vmu_store_commit_end(&S);
        g_hook_armed = 0;
    }
}

static void test_mid_snapshot_write(void)
{
    section("a write landing in the middle of a snapshot is never saved half-old, half-new");
    setup(true, 100, 1000, 500);
    vmu_store_attach_sd(&S, true); tick(5); vmu_store_poll_swap(&S, false); tick(5);
    uint8_t *live = vmu_store_live(&S);
    memset(live, 0x11, VMU_STORE_BLOCK_SIZE);       /* block 0 starts as 0x11 */
    console_write(live, 7, 0x77);                   /* something dirty so a flush happens */
    g_hook_live = live;
    vmu_store_hook_copy = hook_copy;
    g_hook_armed = 1;
    tick(500);                                      /* the flush: its first copy is interrupted by the write above */
    vmu_store_hook_copy = NULL;
    file_t *f = find_file("vmu_a.bin");
    CHECK(f != NULL);
    if (f)
    {
        CHECK(uniform(f->data, VMU_STORE_BLOCK_SIZE));            /* not torn */
        CHECK(f->data[0] == 0xEE);                                /* the retry saw the finished write */
        CHECK(f->data[7 * 512] == 0x77);
    }
    /* The write landed after the dirty flag was cleared, so the module cannot prove this save contains it and stays dirty.
     * That costs one redundant save after the next idle period, never a lost write. */
    CHECK(vmu_store_status(&S).dirty);
    int saves = g_save_calls;
    tick(500);
    CHECK_EQ(g_save_calls, saves + 1);
    CHECK(!vmu_store_status(&S).dirty);
    f = find_file("vmu_a.bin");
    CHECK(f && uniform(f->data, VMU_STORE_BLOCK_SIZE) && f->data[0] == 0xEE);
}


/* A GameID rewritten while the service core is reading it must not be used half-old, half-new. */
static int g_gid_hook_fired;
static uint8_t g_new_id[12] = "SECOND-ID";
static void hook_gameid(void)
{
    if (g_gid_hook_fired) return;
    g_gid_hook_fired = 1;
    vmu_store_note_game_id(&S, g_new_id, 12);       /* the Maple core publishes a new GameID mid-read */
}

static void test_game_id_rewritten_mid_read(void)
{
    section("a GameID rewritten mid-read is not used; the next tick picks up the new one");
    setup(true, 100, 1000, 500);
    vmu_store_attach_sd(&S, true); tick(5); vmu_store_poll_swap(&S, false); tick(5);
    uint8_t first[12] = "FIRST-ID";
    vmu_store_note_game_id(&S, first, 12);
    g_gid_hook_fired = 0;
    vmu_store_hook_gameid = hook_gameid;
    g_game_changed_calls = 0;
    tick(1);
    vmu_store_hook_gameid = NULL;
    CHECK_EQ(g_game_changed_calls, 0);              /* the torn read was discarded, nothing acted on */
    tick(1);
    CHECK_EQ(g_game_changed_calls, 1);
    CHECK_EQ(g_game_changed_hash, vmu_store_hash(g_new_id, 12));   /* and it is the NEW id, whole */
}

/* ------------------------------------------------------------ stress with real threads */

#define NGAMES 3
#define MODEL_BLOCKS 32
static uint8_t g_model[NGAMES + 1][VMU_STORE_BANKS][MODEL_BLOCKS];     /* 0 = never written */
static uint8_t g_ids[NGAMES][12] = { "STRESS-ONE", "STRESS-TWO", "STRESS-THREE" };
static uint32_t g_hashes[NGAMES];
static volatile int g_stop_all, g_writing;
static long g_writes_done, g_swaps_done;

static int game_index(uint32_t h)
{
    for (int i = 0; i < NGAMES; i++) if (g_hashes[i] == h) return i + 1;
    return 0;
}

static void *maple_thread(void *arg)
{
    (void)arg;
    g_maple_tid = pthread_self(); g_maple_tid_set = 1;
    vmu_store_set_maple_running(&S, true);
    uint8_t *live = vmu_store_live(&S);
    unsigned seed = 1234, counter = 0;
    int gi = 0; uint8_t bank = 0;
    long iter = 0;
    while (!g_stop_all)
    {
        uint8_t *nl = vmu_store_poll_swap(&S, false);
        if (nl)
        {
            live = nl;
            uint32_t gh; uint8_t gb; vmu_store_get_live(&S, &gh, &gb);
            gi = game_index(gh); bank = gb;
            g_swaps_done++;
        }
        if (g_writing)
        {
            int blk = (int)(rand_r(&seed) % MODEL_BLOCKS);
            uint8_t v = (uint8_t)(1 + (counter++ % 250));
            vmu_store_commit_begin(&S);
            memset(live + blk * VMU_STORE_BLOCK_SIZE, v, 256);
            if ((counter & 7) == 0) usleep(2);                 /* sometimes widen the race window mid-copy */
            memset(live + blk * VMU_STORE_BLOCK_SIZE + 256, v, 256);
            vmu_store_commit_end(&S);
            g_model[gi][bank][blk] = v;
            g_writes_done++;
        }
        if ((++iter % 400) == 0 && g_writing)          /* game changes stop with the writes, so the drain can settle */
            vmu_store_note_game_id(&S, g_ids[rand_r(&seed) % NGAMES], 12);
        if ((iter % 3) == 0) usleep((useconds_t)(rand_r(&seed) % 120));
    }
    return NULL;
}

static void *service_thread(void *arg)
{
    (void)arg;
    while (!g_stop_all) { vmu_store_service(&S); usleep(400); }
    return NULL;
}

static void *requester_thread(void *arg)
{
    (void)arg;
    unsigned seed = 99;
    while (!g_stop_all)
    {
        vmu_store_request_bank(&S, (uint8_t)(rand_r(&seed) % VMU_STORE_BANKS));
        usleep(2000 + rand_r(&seed) % 6000);
    }
    return NULL;
}

static void test_stress(void)
{
    section("stress: real threads, slow card, constant writes, bank and game switching");
    setup(false, 5, 40, 5);
    g_use_fake_clock = 0;
    g_io_delay_us = 1500;
    for (int i = 0; i < NGAMES; i++) g_hashes[i] = vmu_store_hash(g_ids[i], 12);
    memset(g_model, 0, sizeof(g_model));
    g_stop_all = 0; g_writing = 1; g_writes_done = g_swaps_done = 0;
    vmu_store_attach_sd(&S, true);

    pthread_t tm, ts, tr;
    pthread_create(&tm, NULL, maple_thread, NULL);
    pthread_create(&ts, NULL, service_thread, NULL);
    pthread_create(&tr, NULL, requester_thread, NULL);
    sleep(3);

    /* stop making changes, let everything drain, then compare */
    g_writing = 0;
    pthread_cancel(tr); pthread_join(tr, NULL);
    for (int waited = 0, quiet = 0; waited < 30000 && quiet < 300; waited += 10)   /* generous: a busy machine slows the threads */
    {
        vmu_store_status_t st = vmu_store_status(&S);
        quiet = (!st.busy && !st.dirty) ? quiet + 10 : 0;
        usleep(10000);
    }
    g_stop_all = 1;
    pthread_join(tm, NULL); pthread_join(ts, NULL);

    vmu_store_status_t st = vmu_store_status(&S);
    printf("  %ld block writes, %ld image swaps, %u saves, %u loads\n", g_writes_done, g_swaps_done, st.saves, st.loads);
    CHECK(g_writes_done > 1000);
    CHECK(g_swaps_done > 5);
    CHECK_EQ(g_maple_sd_violations, 0);                  /* the Maple thread never touched the card */
    CHECK(!st.busy && !st.dirty);

    int torn = 0, mismatched = 0, checked = 0;
    for (int gi = 0; gi <= NGAMES; gi++)
        for (int b = 0; b < VMU_STORE_BANKS; b++)
        {
            char name[VMU_STORE_NAME_MAX];
            vmu_store_filename(gi ? g_hashes[gi - 1] : 0, (uint8_t)b, name, sizeof(name));
            int any = 0;
            for (int k = 0; k < MODEL_BLOCKS; k++) any |= g_model[gi][b][k] != 0;
            file_t *f = find_file(name);
            if (!any) continue;                          /* never written: no requirement */
            CHECK(f != NULL);
            if (!f) continue;
            checked++;
            for (int k = 0; k < MODEL_BLOCKS; k++)
            {
                const uint8_t *blk = f->data + k * VMU_STORE_BLOCK_SIZE;
                if (!uniform(blk, VMU_STORE_BLOCK_SIZE)) { torn++; continue; }
                uint8_t expect = g_model[gi][b][k] ? g_model[gi][b][k] : 0xFF;
                if (blk[0] != expect) mismatched++;
            }
        }
    printf("  %d bank files checked against the model\n", checked);
    CHECK(checked >= 3);
    CHECK_EQ(torn, 0);                                   /* no half-written blocks ever reached the card */
    CHECK_EQ(mismatched, 0);                             /* no lost or stale writes */
}

int main(void)
{
    struct { void (*fn)(void); } tests[] = {
        { test_naming_and_hash }, { test_attach_and_flush_policy }, { test_save_failure }, { test_unreadable_bank }, { test_card_comes_late }, { test_card_drops_out }, { test_bank_switch_keeps_late_writes },
        { test_game_id }, { test_no_card_and_torn_snapshot }, { test_mid_snapshot_write }, { test_game_id_rewritten_mid_read }, { test_stress },
    };
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
    {
        tests[i].fn();
        printf("  -> %s\n", g_fail == g_base ? "ok" : "FAILED");
    }
    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
