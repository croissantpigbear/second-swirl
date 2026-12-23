#pragma once

// The VMU as the rest of the firmware sees it: its size, its ten banks and its screen. vmu.c does the work with vmu_store.c.

#include <stdint.h>
#include <stdbool.h>

// ── VMU Storage Geometry ──────────────────────────────────────────────────────
// Mirrors a real Dreamcast VMU: 200 user blocks × 512 bytes = 100 KB user data.
// The whole image is 256 × 512 = 128 KB (includes FAT, directory, etc.).
#define VMU_BLOCK_SIZE      512
#define VMU_NUM_BLOCKS      256
#define VMU_IMAGE_SIZE      (VMU_BLOCK_SIZE * VMU_NUM_BLOCKS)   // 128 KB
#define VMU_NUM_BANKS       10   // bank slots 0-9 (per-game VMU swap)

// ── VMU LCD ───────────────────────────────────────────────────────────────────
// 48 × 32 pixels, 1 bpp, row-major.  Total: 192 bytes.
#define VMU_LCD_WIDTH       48
#define VMU_LCD_HEIGHT      32
#define VMU_LCD_BYTES       ((VMU_LCD_WIDTH * VMU_LCD_HEIGHT) / 8)  // 192

// ── Public API ────────────────────────────────────────────────────────────────

// Start with an empty, formatted VMU in RAM.
void vmu_init(void);

// Called after sd_init() to attach SD card storage and load the VMU image.
// With no file for the bank, it stays an empty, formatted VMU.
void vmu_sd_attach(bool available);

// Ask for a different bank (0-9). Returns at once: the service loop loads it, swaps it in and saves the old one (vmu_store.h).
void vmu_set_bank(uint8_t bank);
uint8_t vmu_get_bank(void);

// No longer used (core/mpd.c answers the console now); kept so old callers still link.
// raw_req: pointer to request payload (after header word), req_words: payload word count.
// raw_resp: output buffer (max 256 words), returns response byte count (including CRC).
uint32_t vmu_handle_command(uint8_t cmd, uint8_t dest, uint8_t src,
                             const uint32_t *raw_req, uint8_t req_words,
                             uint8_t *raw_resp);

// Returns pointer to the 192-byte LCD framebuffer (updated on SET_CONDITION LCD writes).
const uint8_t *vmu_get_lcd(void);

// Returns true if the LCD content has changed since last call (clears the flag).
bool vmu_lcd_dirty(void);

// Called by maple.c when a GAME_ID command arrives; the game's own banks are then used.
void vmu_on_game_id(const uint8_t *game_id, uint8_t len);
