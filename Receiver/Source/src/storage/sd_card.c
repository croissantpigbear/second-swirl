// sd_card.c: the SD card and its file system. Core 1 only, except for sd_init() and the first load at start-up.
#include "sd_card.h"
#include "config.h"

// no-OS-FatFS-SD-SDIO-SPI-RPi-Pico headers
#include "ff.h"
#include "diskio.h"
#include "hw_config.h"
// sd_card.h from the library (different from our sd_card.h — resolved by include order)
#include "sd_driver/sd_card.h"
#include "sd_driver/SPI/my_spi.h"

#include <stdio.h>
#include <string.h>

// ── FatFS mount object ────────────────────────────────────────────────────────
static FATFS g_fs;
static bool  g_mounted = false;
static bool  g_seen;            // a card has been mounted since power-on...
static CID_t g_cid;             // ...and this is its built-in serial number

// ── Hardware configuration (no-OS-FatFS required callbacks) ──────────────────
// The library calls sd_get_num() and sd_get_by_num() to enumerate SD cards.

static spi_t g_spi_hw = {
    .hw_inst   = spi1,
    .miso_gpio = VMU_SD_MISO_PIN,
    .mosi_gpio = VMU_SD_MOSI_PIN,
    .sck_gpio  = VMU_SD_SCK_PIN,
    .baud_rate = VMU_SD_BAUD,
    .spi_mode  = 0,
    .no_miso_gpio_pull_up = false,
};

static sd_spi_if_t g_spi_if = {
    .spi      = &g_spi_hw,
    .ss_gpio  = VMU_SD_CS_PIN,
    .set_drive_strength = false,
};

static sd_card_t g_sd_card = {
    .type         = SD_IF_SPI,
    .spi_if_p     = &g_spi_if,
    .use_card_detect = false,
};

// Required by no-OS-FatFS: return the number of SD cards in the system.
size_t sd_get_num(void) { return 1; }

// Required by no-OS-FatFS: return the SD card descriptor at index num.
sd_card_t *sd_get_by_num(size_t num) {
    if (num == 0) return &g_sd_card;
    return NULL;
}

// ── Public API ────────────────────────────────────────────────────────────────
bool sd_init(void) {
    // Initialise the SPI driver and SD card hardware (the driver only once; the card each time it was gone)
    if (!sd_init_driver()) {
        printf("[sd] sd_init_driver failed\n");
        g_mounted = false;
        return false;
    }
    // Mount the FAT filesystem on drive "0:"
    FRESULT fr = f_mount(&g_fs, "0:", 1);
    if (fr != FR_OK) {
        printf("[sd] f_mount failed: %d\n", (int)fr);
        g_mounted = false;
        return false;
    }
    g_mounted = true;
    g_seen = true;
    memcpy(&g_cid, &g_sd_card.state.CID, sizeof(g_cid));
    printf("[sd] mounted on SPI1 (SCK=GP%u MOSI=GP%u MISO=GP%u CS=GP%u)\n",
           VMU_SD_SCK_PIN, VMU_SD_MOSI_PIN, VMU_SD_MISO_PIN, VMU_SD_CS_PIN);
    return true;
}

// There is no "card inserted" switch, so ask the card itself. That takes a millisecond or two when there is none; only when one
// answers is it started up properly.
#define POLL_MS         2000
#define POLL_UNUSABLE_MS 10000      // a card that answers but can't be used (not FAT, say): try less often

sd_event_t sd_poll(uint32_t now_ms) {
    static uint32_t next_ms = POLL_MS;
    if ((int32_t)(now_ms - next_ms) < 0) return SD_EV_NONE;
    next_ms = now_ms + POLL_MS;

    bool answers = g_sd_card.sd_test_com && g_sd_card.sd_test_com(&g_sd_card);
    if (g_mounted) {
        if (answers) return SD_EV_NONE;
        g_mounted = false;
        printf("[sd] the card is gone\n");
        return SD_EV_GONE;
    }
    if (!answers) return SD_EV_NONE;

    CID_t before;
    memcpy(&before, &g_cid, sizeof(before));
    bool seen = g_seen;
    if (!sd_init()) {
        next_ms = now_ms + POLL_UNUSABLE_MS;
        return SD_EV_NONE;
    }
    return seen && memcmp(&before, &g_cid, sizeof(before)) == 0 ? SD_EV_BACK : SD_EV_NEW;
}

bool sd_file_exists(const char *filename) {
    if (!g_mounted) return false;
    FILINFO fno;
    return f_stat(filename, &fno) == FR_OK;
}
