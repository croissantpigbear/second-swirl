#pragma once

#include <stdint.h>
#include <stdbool.h>

// ── SD Card / FatFS Interface ─────────────────────────────────────────────────
// Uses no-OS-FatFS-SD-SDIO-SPI-RPi-Pico via SPI1 on GPIOs 10-13 (config.h).
// The banks themselves are read and written by vmu_file.c.

// Initialise SPI and mount the FAT filesystem.
// Returns true on success, false if no card or mount failed.
bool sd_init(void);

// True if the file exists on the mounted card.
bool sd_file_exists(const char *filename);
