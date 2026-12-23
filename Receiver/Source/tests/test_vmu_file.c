/**
 * test_vmu_file.c
 *
 * A bank's file (src/storage/vmu_file.c) against the REAL FatFS the firmware uses, on a RAM disk (FAT and FAT32):
 * the power is cut after every single sector write of a save, and each time the bank must come back whole, as the save
 * before or the new one. Also damaged files, read errors, a full card, and a deleted file.
 *
 *   make test_vmu_file FATFS=/path/to/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico/src
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ff.h"
#include "diskio.h"
#include "vmu_file.h"
#include "games.h"
#include "sd_paths.h"
#include "maple/vmu_format.h"
#include "maple/vmu_store.h"

static int g_checks, g_fail;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- RAM disk: can lose power after N writes, and be put back as it was (an undo log) ---- */
#define MAX_SECTORS 140000u
static uint8_t disk[MAX_SECTORS][512];
static unsigned sectors;
static long budget = -1;                /* writes until the power goes; -1 = no limit */
static long writes;
static int  read_errors;                /* fail this many data reads */
static bool logging;
static struct { LBA_t s; uint8_t was[512]; } undo[4096];
static int nundo;
DSTATUS disk_status(BYTE p) { return p ? STA_NOINIT : 0; }
DSTATUS disk_initialize(BYTE p) { return p ? STA_NOINIT : 0; }
DRESULT disk_read(BYTE p, BYTE *b, LBA_t s, UINT n)
{
    if (p || s + n > sectors) return RES_PARERR;
    if (n > 1 && read_errors) { read_errors--; return RES_ERROR; }
    memcpy(b, disk[s], n * 512u);
    return RES_OK;
}
DRESULT disk_write(BYTE p, const BYTE *b, LBA_t s, UINT n)
{
    if (p || s + n > sectors) return RES_PARERR;
    for (UINT i = 0; i < n; i++)
    {
        writes++;
        if (budget == 0) continue;      /* off: nothing arrives any more */
        if (budget > 0) budget--;
        if (logging && nundo < 4096) { undo[nundo].s = s + i; memcpy(undo[nundo++].was, disk[s + i], 512); }
        memcpy(disk[s + i], b + i * 512u, 512);
    }
    return RES_OK;
}
DRESULT disk_ioctl(BYTE p, BYTE c, void *b)
{
    if (p) return RES_PARERR;
    if (c == GET_SECTOR_COUNT) *(LBA_t *)b = sectors;
    if (c == GET_SECTOR_SIZE) *(WORD *)b = 512;
    if (c == GET_BLOCK_SIZE) *(DWORD *)b = 1;
    return RES_OK;
}
DWORD get_fattime(void) { return ((DWORD)(2026 - 1980) << 25) | (12u << 21) | (23u << 16); }

static FATFS fs;
static uint8_t A[VMU_FILE_SIZE], B[VMU_FILE_SIZE], C[VMU_FILE_SIZE], got[VMU_FILE_SIZE];
static void fill(uint8_t *p, unsigned seed) { srand(seed); for (int i = 0; i < VMU_FILE_SIZE; i++) p[i] = (uint8_t)rand(); }
static bool is(const uint8_t *x) { return memcmp(got, x, VMU_FILE_SIZE) == 0; }
static void power_on(void) { budget = -1; CHECK(f_mount(&fs, "0:", 1) == FR_OK); memset(got, 0, sizeof(got)); }
static long size_on_card(const char *p) { FILINFO f; return f_stat(p, &f) == FR_OK ? (long)f.fsize : -1; }
static void put(const char *p, const uint8_t *data, UINT n)
{ FIL f; UINT bw; CHECK(f_open(&f, p, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK); CHECK(f_write(&f, data, n, &bw) == FR_OK && bw == n); CHECK(f_close(&f) == FR_OK); }
static void format(BYTE type, unsigned n)
{
    static BYTE work[4096];
    sectors = n; logging = false; nundo = 0; budget = -1; read_errors = 0;
    memset(disk, 0, (size_t)n * 512u);
    MKFS_PARM opt = { type, 0, 0, 0, 0 };
    CHECK(f_mkfs("0:", &opt, work, sizeof(work)) == FR_OK);
    CHECK(f_mount(&fs, "0:", 1) == FR_OK);
    CHECK(f_mkdir("VMU") == FR_OK && f_mkdir("VMU/Sonic Adventure (T-8101N)") == FR_OK);
}
#define BANK "VMU/Sonic Adventure (T-8101N)/bank0.bin"

/* cut the power at every write of a save over an existing one (`saves_before`: 0 none, 1 no backup yet, 2 with a backup) */
static void power_cuts(const char *what, int saves_before)
{
    if (saves_before >= 2) CHECK(vmu_file_save(C, BANK));
    if (saves_before >= 1) CHECK(vmu_file_save(A, BANK));
    logging = true; nundo = 0; writes = 0;
    CHECK(vmu_file_save(B, BANK));
    long total = writes;
    int old = 0, fresh = 0, lost = 0;
    for (long cut = 0; cut <= total; cut++)
    {
        while (nundo) { nundo--; memcpy(disk[undo[nundo].s], undo[nundo].was, 512); }
        power_on();
        budget = cut;
        vmu_file_save(B, BANK);
        power_on();
        vmu_file_result_t r = vmu_file_load(got, BANK);
        if (r == VMU_FILE_OK && is(B)) fresh++;
        else if (saves_before ? (r == VMU_FILE_OK && is(A)) : r == VMU_FILE_MISSING) old++;
        else lost++;
        if (!vmu_file_save(C, BANK) || vmu_file_load(got, BANK) != VMU_FILE_OK || !is(C)) lost++;       /* and it goes on working */
    }
    logging = false; nundo = 0;
    printf("  %s: %ld cuts: the save before %d, the new save %d, lost %d\n", what, total + 1, old, fresh, lost);
    CHECK(lost == 0 && old > 0 && fresh > 0);
}

static void everything(BYTE type, unsigned n, const char *name)
{
    printf("%s: the power is cut at every write of a save\n", name);
    format(type, n); power_cuts("first save of a bank", 0);
    format(type, n); power_cuts("second save", 1);
    format(type, n); power_cuts("later saves", 2);

    printf("%s: other trouble\n", name);
    format(type, n);
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_MISSING);
    CHECK(vmu_file_load(got, "VMU/No such game/bank0.bin") == VMU_FILE_MISSING);
    CHECK(vmu_file_save(A, BANK) && size_on_card(BANK ".bak") == -1);
    CHECK(vmu_file_save(B, BANK) && size_on_card(BANK ".new") == -1);
    CHECK(vmu_file_load(got, BANK ".bak") == VMU_FILE_OK && is(A));             /* the save before is the backup */

    read_errors = 2;                                                            /* a one-off read error is retried */
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_OK && is(B));
    read_errors = 100;                                                          /* a lasting one is a failure, never "missing" */
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_FAILED);
    read_errors = 0;
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_OK && is(B));

    put(BANK, C, 70000);                                                        /* cut off, as the older firmware could leave it */
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_OK && is(A));
    CHECK(size_on_card(BANK ".bad") == 70000);
    CHECK(vmu_file_save(B, BANK) && vmu_file_load(got, BANK) == VMU_FILE_OK && is(B));
    CHECK(vmu_file_load(got, BANK ".bak") == VMU_FILE_OK && is(A));             /* the backup it came from is still there */

    CHECK(vmu_file_exists(BANK) == VMU_FILE_OK && vmu_file_exists("VMU/None/bank0.bin") == VMU_FILE_MISSING);
    CHECK(f_rename(BANK, BANK ".new") == FR_OK && vmu_file_exists(BANK) == VMU_FILE_OK);     /* only its last step was missing */
    CHECK(f_rename(BANK ".new", BANK) == FR_OK);
    CHECK(f_unlink(BANK) == FR_OK);                                             /* deleted on a computer: a fresh start */
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_MISSING && vmu_file_exists(BANK) == VMU_FILE_MISSING);

    CHECK(vmu_file_save(A, BANK));                                              /* a full card: the save fails, nothing is lost */
    FIL f; UINT bw; CHECK(f_open(&f, "filler", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK);
    do { if (f_write(&f, C, VMU_FILE_SIZE, &bw) != FR_OK) break; } while (bw == VMU_FILE_SIZE);
    f_close(&f);
    CHECK(!vmu_file_save(B, BANK));
    CHECK(vmu_file_load(got, BANK) == VMU_FILE_OK && is(A));
    CHECK(f_unlink("filler") == FR_OK);
    CHECK(vmu_file_save(B, BANK) && vmu_file_load(got, BANK) == VMU_FILE_OK && is(B));
}

static uint32_t code(const char *id) { return vmu_store_hash((const uint8_t *)id, strlen(id)); }

static void saves_and_games(void)
{
    printf("which banks hold saves, and the list of games played\n");
    format(FM_FAT32, MAX_SECTORS);
    CHECK(f_unlink("VMU/Sonic Adventure (T-8101N)") == FR_OK);                  /* (format() makes it for the other tests) */
    CHECK(sd_mkdirs("VMU/Sonic Adventure (MK-51000)") && sd_mkdirs("VMU/T-1234N") && sd_mkdirs("VMU/Rez (HDR-0172)"));
    static uint8_t img[VMU_FILE_SIZE];
    vmu_format(img);
    CHECK(vmu_file_has_saves("VMU/T-1234N/bank0.bin") == 0);                    /* no file */
    CHECK(vmu_file_save(img, "VMU/T-1234N/bank0.bin") && vmu_file_has_saves("VMU/T-1234N/bank0.bin") == 0 && !vmu_has_saves(img));
    img[(253 - 12) * 512 + 480] = 0x33;                                         /* the very last entry of the directory */
    CHECK(vmu_has_saves(img) && vmu_file_save(img, "VMU/T-1234N/bank0.bin") && vmu_file_has_saves("VMU/T-1234N/bank0.bin") == 1);
    memset(img, 0xFF, sizeof(img)); CHECK(!vmu_has_saves(img));                  /* a file written out blank */

    static game_entry_t g[GAMES_MAX];
    int n = games_list(g, GAMES_MAX);                                           /* no list yet: the folders */
    CHECK(n == 3);
    CHECK(games_note(code("HDR-0172"), "Rez") && games_note(0x1234ABCDu, "") && games_note(code("MK-51000"), "Sonic <Adventure> & \"more\" words here"));
    n = games_list(g, GAMES_MAX);
    CHECK(n == 4 && g[0].hash == code("MK-51000") && strcmp(g[0].name, "Sonic  Adventure     more  ") == 0);
    CHECK(g[1].hash == 0x1234ABCDu && strcmp(g[1].name, "Game_1234ABCD") == 0);
    CHECK(strcmp(g[2].name, "Rez") == 0 && strcmp(g[3].name, "T-1234N") == 0 && g[3].hash == code("T-1234N"));
    long w = writes; CHECK(games_note(code("MK-51000"), "Sonic <Adventure> & \"more\" words here") && writes == w);   /* already on top */
    for (unsigned i = 0; i < 60; i++) { char nm[20]; snprintf(nm, sizeof(nm), "Game %u", i); CHECK(games_note(0x5000u + i, nm)); }
    n = games_list(g, GAMES_MAX);
    CHECK(n == 23 && g[0].hash == 0x5000u + 59 && g[19].hash == 0x5000u + 40);  /* the last 20, then the folders */
    FIL f; UINT bw; CHECK(f_open(&f, "VMU/recent.txt", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK);
    f_write(&f, "rubbish\r\n\r\n1234 x\r\n0000ABCD Mine\r\n00000000 none", 45, &bw); f_close(&f);
    n = games_list(g, GAMES_MAX);
    CHECK(n == 4 && g[0].hash == 0xABCD && strcmp(g[0].name, "Mine") == 0);     /* edited by hand: what makes sense is used */
    CHECK(games_list(g, 2) == 2);
}

int main(void)
{
    saves_and_games();
    fill(A, 1); fill(B, 2); fill(C, 3);
    everything(FM_FAT, 8192, "FAT");
    everything(FM_FAT32, MAX_SECTORS, "FAT32");
    printf("\n%d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
