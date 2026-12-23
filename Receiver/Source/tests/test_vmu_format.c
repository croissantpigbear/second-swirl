/**
 * test_vmu_format.c
 *
 * A freshly formatted image, read back the way the Dreamcast's file system reads a VMU: the root block's marker and layout,
 * the FAT (free blocks, the chains for the root, the FAT and the directory), and an empty directory. Then the storage module
 * hands formatted images to the console for new banks, for blank files, and with no card; and leaves real saves alone.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vmu_format.h"
#include "vmu_store.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { g_checks++; long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, _a, _b); } } while (0)

static uint8_t img[VMU_FMT_IMAGE_SIZE];
static unsigned le16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static const uint8_t *blk(const uint8_t *im, unsigned b) { return im + b * 512; }
static unsigned fat(const uint8_t *im, unsigned b) { return le16(blk(im, 254) + 2 * b); }

/* follow a chain the way the BIOS does; returns its length, or -1 if it loops or runs off the end */
static int chain_len(const uint8_t *im, unsigned start)
{
    int n = 0;
    unsigned b = start;
    while (n < 300)
    {
        n++;
        unsigned next = fat(im, b);
        if (next == VMU_FMT_FAT_EOF) return n;
        if (next > 255) return -1;
        b = next;
    }
    return -1;
}

static void check_formatted(const uint8_t *im)
{
    const uint8_t *r = blk(im, 255);
    for (int i = 0; i < 16; i++) CHECK_EQ(r[i], 0x55);
    CHECK_EQ(le16(r + 0x40), 255);
    CHECK_EQ(le16(r + 0x44), 255);
    CHECK_EQ(le16(r + 0x46), 254);
    CHECK_EQ(le16(r + 0x48), 1);
    CHECK_EQ(le16(r + 0x4A), 253);
    CHECK_EQ(le16(r + 0x4C), 13);
    CHECK_EQ(le16(r + 0x50), 200);
    CHECK_EQ(le16(r + 0x52), 31);
    CHECK_EQ(r[0x30], 0x20);                                    /* a BCD date */

    CHECK_EQ(fat(im, 255), VMU_FMT_FAT_EOF);
    CHECK_EQ(fat(im, 254), VMU_FMT_FAT_EOF);
    CHECK_EQ(chain_len(im, 253), 13);                           /* the directory: 253 down to 241 */
    CHECK_EQ(fat(im, 241), VMU_FMT_FAT_EOF);
    for (unsigned b = 242; b <= 253; b++) CHECK_EQ(fat(im, b), b - 1);
    int free_user = 0, free_other = 0;
    for (unsigned b = 0; b < 200; b++) free_user += fat(im, b) == VMU_FMT_FAT_FREE;
    for (unsigned b = 200; b < 241; b++) free_other += fat(im, b) == VMU_FMT_FAT_FREE;
    CHECK_EQ(free_user, 200);                                   /* the BIOS shows "200 blocks free" */
    CHECK_EQ(free_other, 41);

    int used_entries = 0;                                       /* an empty directory: every 32-byte entry has file type 0 */
    for (unsigned b = 241; b <= 253; b++)
        for (unsigned e = 0; e < 512; e += 32) used_entries += blk(im, b)[e] != 0;
    CHECK_EQ(used_entries, 0);
    CHECK(vmu_is_formatted(im));
    CHECK(!vmu_is_blank(im));
}

/* ---- the storage module, with a fake card ---- */
#define NFILES 16
static struct { char name[32]; uint8_t *data; } files[NFILES];
static int nfiles;
static bool card = true;
static uint32_t now;
static uint8_t buf_a[VMU_STORE_IMAGE_SIZE], buf_b[VMU_STORE_IMAGE_SIZE];
static int find(const char *n) { for (int i = 0; i < nfiles; i++) if (!strcmp(files[i].name, n)) return i; return -1; }
static int be_load(uint8_t *im, const char *n) { int i = find(n); if (!card || i < 0) return false; memcpy(im, files[i].data, VMU_STORE_IMAGE_SIZE); return true; }
static bool be_save(const uint8_t *im, const char *n)
{
    if (!card) return false;
    int i = find(n);
    if (i < 0) { i = nfiles++; snprintf(files[i].name, 32, "%s", n); files[i].data = malloc(VMU_STORE_IMAGE_SIZE); }
    memcpy(files[i].data, im, VMU_STORE_IMAGE_SIZE);
    return true;
}
static uint32_t be_now(void) { return now; }
static void put(const char *n, const uint8_t *im) { be_save(im, n); }

static void settle(vmu_store_t *s)
{
    for (int i = 0; i < 20; i++) { now += 20; vmu_store_service(s); vmu_store_poll_swap(s, false); }
}

int main(void)
{
    printf("a formatted image reads back like a real, empty VMU\n");
    memset(img, 0xA5, sizeof(img));
    vmu_format(img);
    check_formatted(img);
    CHECK_EQ(img[0], 0xFF);                                     /* user blocks left erased */
    CHECK_EQ(img[199 * 512 + 511], 0xFF);
    CHECK(!vmu_is_formatted(buf_b));                            /* all zero: not formatted */
    memset(buf_b, 0xFF, sizeof(buf_b));
    CHECK(vmu_is_blank(buf_b));
    buf_b[77777] = 0xFE;
    CHECK(!vmu_is_blank(buf_b));

    printf("the storage module: formatted at start-up, for new banks, for blank files, without a card; saves untouched\n");
    static const vmu_store_backend_t be = { be_load, be_save, be_now, NULL, NULL, NULL, NULL };
    vmu_store_t s;
    vmu_store_init(&s, &be, NULL, buf_a, buf_b);
    vmu_store_set_maple_running(&s, true);
    check_formatted(vmu_store_live(&s));                        /* before any card is attached */

    static uint8_t blank[VMU_STORE_IMAGE_SIZE], save[VMU_STORE_IMAGE_SIZE];
    memset(blank, 0xFF, sizeof(blank));
    put("vmu_b.bin", blank);                                    /* bank 1: written out blank by the original firmware */
    vmu_format(save);
    memset(save + 10 * 512, 0x42, 512);                         /* bank 2: a real save */
    put("vmu_c.bin", save);
    static uint8_t odd[VMU_STORE_IMAGE_SIZE];
    memset(odd, 0x11, sizeof(odd));                             /* bank 3: not blank, not formatted: left exactly as it is */
    put("vmu_d.bin", odd);

    vmu_store_attach_sd(&s, true);
    settle(&s);
    check_formatted(vmu_store_live(&s));                        /* bank 0: no file */
    CHECK_EQ(find("vmu_a.bin"), -1);                            /* and nothing written for it */

    vmu_store_request_bank(&s, 1); settle(&s);
    CHECK_EQ(vmu_store_status(&s).bank, 1);
    check_formatted(vmu_store_live(&s));
    vmu_store_request_bank(&s, 2); settle(&s);
    CHECK(memcmp(vmu_store_live(&s), save, sizeof(save)) == 0);
    vmu_store_request_bank(&s, 3); settle(&s);
    CHECK(memcmp(vmu_store_live(&s), odd, sizeof(odd)) == 0);

    card = false;
    vmu_store_attach_sd(&s, false);
    vmu_store_request_bank(&s, 5); settle(&s);
    CHECK_EQ(vmu_store_status(&s).bank, 5);
    check_formatted(vmu_store_live(&s));                        /* no card: still a usable, formatted VMU */

    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
