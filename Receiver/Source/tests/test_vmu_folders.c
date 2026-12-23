/**
 * test_vmu_folders.c
 *
 * Per-game folders in the storage module: the folder is resolved once per new game (on the service core), every load and
 * save of that game uses it, and an image retired by a switch is saved into ITS game's folder, not the new game's.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vmu_store.h"
#include "vmu_format.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

#define NF 32
static struct { char name[VMU_STORE_NAME_MAX]; uint8_t *data; } files[NF];
static int nfiles, n_dir_calls, n_saves;
static char last_id[64], last_title[128], last_saved[VMU_STORE_NAME_MAX];
static uint32_t now;
static uint8_t buf_a[VMU_STORE_IMAGE_SIZE], buf_b[VMU_STORE_IMAGE_SIZE];

static int find(const char *n) { for (int i = 0; i < nfiles; i++) if (!strcmp(files[i].name, n)) return i; return -1; }
static int be_load(uint8_t *im, const char *n) { int i = find(n); if (i < 0) return VMU_STORE_LOAD_MISSING; memcpy(im, files[i].data, VMU_STORE_IMAGE_SIZE); return VMU_STORE_LOAD_OK; }
static bool be_save(const uint8_t *im, const char *n)
{
    int i = find(n);
    if (i < 0) { i = nfiles++; snprintf(files[i].name, sizeof(files[i].name), "%s", n); files[i].data = malloc(VMU_STORE_IMAGE_SIZE); }
    memcpy(files[i].data, im, VMU_STORE_IMAGE_SIZE);
    n_saves++;
    snprintf(last_saved, sizeof(last_saved), "%s", n);
    return true;
}
static uint32_t be_now(void) { return now; }
/* like vmu.c's: an existing folder for this ID wins (the real one finds it on the card), else a new name */
static struct { char id[64]; char dir[VMU_STORE_DIR_MAX]; } known[8];
static int nknown;
static void be_game_dir(uint32_t h, const char *id, const char *title, char *dir, size_t n)
{
    (void)h;
    n_dir_calls++;
    snprintf(last_id, sizeof(last_id), "%s", id);
    snprintf(last_title, sizeof(last_title), "%s", title);
    for (int i = 0; i < nknown; i++)
        if (!strcmp(known[i].id, id)) { snprintf(dir, n, "%s", known[i].dir); return; }
    if (title[0]) snprintf(dir, n, "VMU/%s (%s)", title, id); else snprintf(dir, n, "VMU/%s", id);
    snprintf(known[nknown].id, sizeof(known[0].id), "%s", id);
    snprintf(known[nknown].dir, sizeof(known[0].dir), "%s", dir);
    nknown++;
}

static vmu_store_t S;
static void tick(int n) { for (int i = 0; i < n; i++) { now += 20; vmu_store_service(&S); vmu_store_poll_swap(&S, false); } }
static void game(const char *id, const char *title) { vmu_store_note_game(&S, (const uint8_t *)id, strlen(id), title, title ? strlen(title) : 0); tick(5); }
static void console_write(int block, uint8_t v)
{
    vmu_store_commit_begin(&S);
    memset(vmu_store_live(&S) + block * 512, v, 512);
    vmu_store_commit_end(&S);
}
static int byte_of(const char *name, int block) { int i = find(name); return i < 0 ? -1 : files[i].data[block * 512]; }

int main(void)
{
    static const vmu_store_backend_t be = { be_load, be_save, be_now, NULL, NULL, be_game_dir, NULL };
    vmu_store_init(&S, &be, NULL, buf_a, buf_b);
    vmu_store_set_maple_running(&S, true);
    vmu_store_attach_sd(&S, true);
    tick(5);

    printf("a game's folder is resolved once, and its banks are files in it\n");
    game("T-8101N", "Sonic Adventure");
    CHECK_EQ(n_dir_calls, 1);
    CHECK(!strcmp(last_id, "T-8101N") && !strcmp(last_title, "Sonic Adventure"));
    CHECK_EQ(vmu_store_status(&S).game_hash, vmu_store_hash((const uint8_t *)"T-8101N", 7));
    console_write(3, 0x51);
    tick(150);                                                   /* 3 s: debounced save */
    CHECK(!strcmp(last_saved, "VMU/Sonic Adventure (T-8101N)/bank0.bin"));
    CHECK_EQ(byte_of("VMU/Sonic Adventure (T-8101N)/bank0.bin", 3), 0x51);
    vmu_store_request_bank(&S, 2); tick(5);
    console_write(3, 0x52); tick(150);
    CHECK_EQ(byte_of("VMU/Sonic Adventure (T-8101N)/bank2.bin", 3), 0x52);
    CHECK_EQ(n_dir_calls, 1);                                    /* a bank switch does not look the folder up again */
    game("T-8101N", "Sonic Adventure");                          /* the same game again (openMenu resends): nothing new */
    CHECK_EQ(n_dir_calls, 1);

    printf("switching games with unsaved changes: the old game's save goes to the OLD game's folder\n");
    vmu_store_request_bank(&S, 0); tick(5);
    console_write(7, 0x77);                                      /* not saved yet */
    game("MK-51035", "Crazy Taxi");
    CHECK_EQ(n_dir_calls, 2);
    CHECK_EQ(byte_of("VMU/Sonic Adventure (T-8101N)/bank0.bin", 7), 0x77);
    CHECK_EQ(byte_of("VMU/Crazy Taxi (MK-51035)/bank0.bin", 7), -1);   /* the new game has no file until it saves */
    CHECK(vmu_store_live(&S)[7 * 512] == 0xFF && vmu_is_formatted(vmu_store_live(&S)));
    console_write(1, 0xC1); tick(150);
    CHECK_EQ(byte_of("VMU/Crazy Taxi (MK-51035)/bank0.bin", 1), 0xC1);

    printf("back to the first game: its saves come back from its folder\n");
    game("T-8101N", "");                                         /* a different (empty) title: still the same game */
    CHECK_EQ(n_dir_calls, 3);
    CHECK(vmu_store_live(&S)[7 * 512] == 0x77 && vmu_store_live(&S)[3 * 512] == 0x51);

    printf("a game ID that is not a product ID keeps the hash-based names\n");
    const uint8_t raw[8] = { 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0 };
    vmu_store_note_game_id(&S, raw, sizeof(raw)); tick(5);
    CHECK_EQ(n_dir_calls, 3);
    console_write(2, 0x22); tick(150);
    char hn[VMU_STORE_NAME_MAX];
    vmu_store_filename(vmu_store_hash(raw, sizeof(raw)), 0, hn, sizeof(hn));
    CHECK_EQ(byte_of(hn, 2), 0x22);
    CHECK(strchr(hn, '/') == NULL);

    printf("no game: MapleSyrup's vmu_a.bin..vmu_j.bin as before\n");
    char p[VMU_STORE_NAME_MAX];
    vmu_store_path("VMU/x", 0, 4, p, sizeof(p));
    CHECK(!strcmp(p, "vmu_e.bin"));
    vmu_store_path("", 0x1234ABCDu, 4, p, sizeof(p));
    CHECK(!strcmp(p, "1234ABCD.V4"));

    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
