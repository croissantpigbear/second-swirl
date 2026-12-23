#pragma once

#include <stdint.h>
#include <stdbool.h>

// ── SD Card / FatFS Interface ─────────────────────────────────────────────────
// Uses no-OS-FatFS-SD-SDIO-SPI-RPi-Pico via SPI1 on GPIOs 10-13 (config.h).
// The banks themselves are read and written by vmu_file.c.

// Initialise SPI and mount the FAT filesystem.
// Returns true on success, false if no card or mount failed.
bool sd_init(void);

// Has the card been taken out or put in? Call it often from core 1; it looks every 2 seconds. A card that wasn't ready at power-on
// is found this way too.
typedef enum {
    SD_EV_NONE = 0,
    SD_EV_GONE,
    SD_EV_BACK,         // the card that went is there again
    SD_EV_NEW,          // the first card, or a different one
} sd_event_t;
sd_event_t sd_poll(uint32_t now_ms);

// True if the file exists on the mounted card.
bool sd_file_exists(const char *filename);
