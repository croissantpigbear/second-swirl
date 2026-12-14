/**
 * test_sd_paths.c
 *
 * The port's SD helpers (src/storage/sd_paths.c) and its folder lookup, against the REAL FatFS that MapleSyrup builds with
 * (no-OS-FatFS-SD-SDIO-SPI-RPi-Pico, its ff15 and ffconf.h: long names, UTF-8), on a 4 MB RAM disk formatted FAT here.
 *
 *   make test_sd_paths FATFS=/path/to/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico/src
 *
 * (CMake downloads that library into build/_deps/no_os_fatfs-src when you build the firmware.)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "sd_paths.h"
#include "vmu_names.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- a RAM disk for FatFS ---- */
#define SECTORS 8192
static uint8_t disk[SECTORS][512];
DSTATUS disk_status(BYTE pdrv) { return pdrv ? STA_NOINIT : 0; }
DSTATUS disk_initialize(BYTE pdrv) { return pdrv ? STA_NOINIT : 0; }
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count)
{ if (pdrv || sector + count > SECTORS) return RES_PARERR; memcpy(buff, disk[sector], count * 512); return RES_OK; }
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count)
{ if (pdrv || sector + count > SECTORS) return RES_PARERR; memcpy(disk[sector], buff, count * 512); return RES_OK; }
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff)
{
    if (pdrv) return RES_PARERR;
    switch (cmd)
    {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)buff = SECTORS; return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = 512; return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    default: return RES_PARERR;
    }
}
DWORD get_fattime(void) { return ((DWORD)(2026 - 1980) << 25) | (10u << 21) | (14u << 16); }

static bool exists(const char *p) { FILINFO f; return f_stat(p, &f) == FR_OK; }
static bool is_dir(const char *p) { FILINFO f; return f_stat(p, &f) == FR_OK && (f.fattrib & AM_DIR); }
static bool put(const char *p, uint8_t fill)
{
    FIL f; UINT bw; static uint8_t buf[512];
    memset(buf, fill, sizeof(buf));
    if (f_open(&f, p, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return false;
    bool ok = f_write(&f, buf, sizeof(buf), &bw) == FR_OK && bw == sizeof(buf);
    f_close(&f);
    return ok;
}
static int first_byte(const char *p)
{
    FIL f; UINT br; uint8_t b;
    if (f_open(&f, p, FA_READ) != FR_OK) return -1;
    int r = (f_read(&f, &b, 1, &br) == FR_OK && br == 1) ? b : -1;
    f_close(&f);
    return r;
}
static bool match_game_id(const char *entry, const void *id) { return vmu_names_matches_id(entry, (const char *)id); }

int main(void)
{
    static FATFS fs;
    static BYTE work[FF_MAX_SS];

    printf("no card mounted: the helpers do nothing and say so\n");
    char out[128];
    CHECK(!sd_mkdirs("VMU/x"));
    CHECK(!sd_find_dir("VMU", match_game_id, "T-8101N", out, sizeof(out)));

    MKFS_PARM opt = { FM_FAT, 0, 0, 0, 0 };
    CHECK(f_mkfs("0:", &opt, work, sizeof(work)) == FR_OK);
    CHECK(f_mount(&fs, "0:", 1) == FR_OK);               /* as MapleSyrup's sd_init() mounts it */

    printf("folders with long names, made as needed\n");
    const char *d1 = "VMU/Sonic Adventure (T-8101N)";
    CHECK(!is_dir("VMU"));
    CHECK(sd_mkdirs(d1));
    CHECK(is_dir("VMU") && is_dir(d1));
    CHECK(sd_mkdirs(d1));                                /* already there: fine */
    CHECK(sd_mkdirs("VMU/Code - Veronica (T-1234)"));
    CHECK(put("VMU/Sonic Adventure (T-8101N)/bank0.bin", 0x51));
    CHECK(first_byte("VMU/Sonic Adventure (T-8101N)/bank0.bin") == 0x51);
    CHECK(put("blocker", 0));
    CHECK(!sd_mkdirs("blocker/sub"));                    /* a file is in the way */
    char longp[300]; memset(longp, 'a', sizeof(longp)); longp[299] = 0;
    CHECK(!sd_mkdirs(longp));                            /* too long: refused, nothing made */
    CHECK(!sd_mkdirs(""));

    printf("a game's folder is found by product ID, as FatFS lists it\n");
    CHECK(sd_find_dir("VMU", match_game_id, "T-8101N", out, sizeof(out)));
    CHECK(strcmp(out, "Sonic Adventure (T-8101N)") == 0); /* the long name, case kept */
    CHECK(sd_find_dir("VMU", match_game_id, "t-8101n", out, sizeof(out)));
    CHECK(!sd_find_dir("VMU", match_game_id, "MK-51035", out, sizeof(out)));
    CHECK(put("VMU/Crazy Taxi (MK-51035)", 0));          /* a FILE with a matching name is not a folder */
    CHECK(!sd_find_dir("VMU", match_game_id, "MK-51035", out, sizeof(out)));
    CHECK(f_rename("VMU/Sonic Adventure (T-8101N)", "VMU/My Sonic saves (T-8101N)") == FR_OK);   /* renamed by hand */
    CHECK(sd_find_dir("VMU", match_game_id, "T-8101N", out, sizeof(out)));
    CHECK(strcmp(out, "My Sonic saves (T-8101N)") == 0);
    char small[8];
    CHECK(!sd_find_dir("VMU", match_game_id, "T-8101N", small, sizeof(small)));   /* would not fit: not returned */
    CHECK(!sd_find_dir("NOPE", match_game_id, "T-8101N", out, sizeof(out)));

    printf("old hash-named saves move into the game's folder; nothing is ever overwritten\n");
    CHECK(put("3F2A91C0.V0", 0xA1));
    CHECK(sd_mkdirs("VMU/Crazy Taxi 2 (MK-51136)"));
    CHECK(sd_rename("3F2A91C0.V0", "VMU/Crazy Taxi 2 (MK-51136)/bank0.bin"));
    CHECK(!exists("3F2A91C0.V0"));
    CHECK(first_byte("VMU/Crazy Taxi 2 (MK-51136)/bank0.bin") == 0xA1);
    CHECK(put("3F2A91C0.V0", 0xB2));
    CHECK(!sd_rename("3F2A91C0.V0", "VMU/Crazy Taxi 2 (MK-51136)/bank0.bin"));     /* target exists: refused */
    CHECK(first_byte("VMU/Crazy Taxi 2 (MK-51136)/bank0.bin") == 0xA1);
    CHECK(first_byte("3F2A91C0.V0") == 0xB2);
    CHECK(!sd_rename("missing.bin", "VMU/x.bin"));
    CHECK(!sd_rename("3F2A91C0.V0", "NOFOLDER/bank0.bin"));                        /* no folder: refused, file kept */
    CHECK(first_byte("3F2A91C0.V0") == 0xB2);

    /* the diagnostics log: restart empties it, later calls append */
    CHECK(sd_append_text("maple_log.txt", "old\n", 4, true));
    CHECK(sd_append_text("maple_log.txt", "head\n", 5, true));
    CHECK(sd_append_text("maple_log.txt", "line 1\n", 7, false));
    {
        FIL f; char buf[32] = {0}; UINT br = 0;
        CHECK(f_open(&f, "maple_log.txt", FA_READ) == FR_OK);
        CHECK(f_read(&f, buf, sizeof(buf) - 1, &br) == FR_OK);
        f_close(&f);
        CHECK(br == 12 && strcmp(buf, "head\nline 1\n") == 0);
    }

    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
