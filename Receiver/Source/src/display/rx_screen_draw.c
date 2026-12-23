/**
 * rx_screen_draw.c: draws the receiver's screen into a framebuffer. See rx_screen_draw.h.
 *
 * Pure C with no hardware access, so the same file also builds into the Dreamwave controller firmware, which uses it to
 * mirror the receiver's screen.
 */

#include "display/rx_screen_draw.h"
#include "display/rx_digits.h"

#include <string.h>

/* ---------------------------------------------------------------- layout
 * The VMU picture at 2x fills the left 96 columns; the strip on the right has the controller, the SD card and the bank. */

#define VMU_W        48
#define VMU_H        32
#define VMU_STRIDE   (VMU_W / 8)
#define VMU_SCALE    2

#define DIV_X        97                 /* vertical divider */
#define STRIP_X0     99
#define STRIP_W      (RX_SCREEN_W - STRIP_X0)   /* 29 */
#define MARK_X       120                /* status marks, right-aligned in the strip */

#define PAD_ICON_X   STRIP_X0
#define PAD_ICON_Y   2
#define PAD_MARK_Y   3

#define SD_ICON_X    (STRIP_X0 + 3)
#define SD_ICON_Y    15
#define SD_MARK_Y    18

#define HDIV_Y       31
#define LABEL_Y      33
#define DIGIT_Y      41
#define USED_Y       62                 /* ten marks, one per bank: a square = it holds saves, a dot = empty */

/* ---------------------------------------------------------------- artwork ('#' = lit) */

static const char *const k_pad_icon[] = {     /* 15 x 9 */
    "..###########..",
    ".#############.",
    "###.#######.###",
    "##...#####.#.##",
    "###.#######.###",
    "###############",
    "####.......####",
    "###.........###",
    ".#...........#.",
};

static const char *const k_sd_icon[] = {      /* 10 x 12 */
    "..########",
    ".#.#.#.#.#",
    "#..#.#.#.#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "#........#",
    "##########",
};

static const char *const k_tick[] = {
    "......#",
    ".....##",
    "#...##.",
    "##.##..",
    ".###...",
    "..#....",
    ".......",
};
static const char *const k_cross[] = {
    "#.....#",
    ".#...#.",
    "..#.#..",
    "...#...",
    "..#.#..",
    ".#...#.",
    "#.....#",
};
static const char *const k_bang[] = {
    "..###..",
    "..###..",
    "..###..",
    "..###..",
    ".......",
    "..###..",
    "..###..",
};
static const char *const k_dot[] = {
    ".......",
    "..###..",
    ".#####.",
    ".#####.",
    ".#####.",
    "..###..",
    ".......",
};
static const char *const k_arrow_down[] = {  /* writing: into the card */
    "..###..",
    "..###..",
    "..###..",
    "#######",
    ".#####.",
    "..###..",
    "...#...",
};
static const char *const k_arrow_up[] = {    /* reading: out of the card */
    "...#...",
    "..###..",
    ".#####.",
    "#######",
    "..###..",
    "..###..",
    "..###..",
};
static const char *const k_bank_label[] = {  /* "BANK", 23 x 7 */
    "####...###..#...#.#...#",
    "#...#.#...#.##..#.#..#.",
    "#...#.#...#.##..#.#.#..",
    "####..#####.#.#.#.##...",
    "#...#.#...#.#..##.#.#..",
    "#...#.#...#.#..##.#..#.",
    "####..#...#.#...#.#...#",
};

#define ART_ROWS(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* The letters of the notices and of "EMPTY", 5 x 7, one byte per row (bit 4 = left) */
static const struct { char c; uint8_t row[7]; } k_letters[] = {
    { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } }, { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
    { 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } }, { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'Y', { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } }, { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } }, { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
    { 'N', { 0x11, 0x19, 0x19, 0x15, 0x13, 0x13, 0x11 } }, { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
    { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } }, { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
};

/* ---------------------------------------------------------------- drawing */

/* Light one pixel; outside the screen it does nothing */
static inline void px(uint8_t *fb, int x, int y)
{
    if ((unsigned)x < RX_SCREEN_W && (unsigned)y < RX_SCREEN_H)
        fb[(y >> 3) * RX_SCREEN_W + x] |= (uint8_t)(1u << (y & 7));
}

/* Draw one of the pictures above; only its lit pixels, so it can go over something */
static void art(uint8_t *fb, int x, int y, const char *const *rows, int nrows)
{
    for (int r = 0; r < nrows; r++)
        for (int c = 0; rows[r][c]; c++)
            if (rows[r][c] == '#')
                px(fb, x + c, y + r);
}

/* A large bank number. Above 9: nothing (used for "not known"). */
static void digit(uint8_t *fb, int x, int y, unsigned d)
{
    if (d > 9)
        return;
    for (int r = 0; r < RX_DIGIT_H; r++)
        for (int c = 0; c < RX_DIGIT_W; c++)
            if (rx_digits[d][r] & (0x8000u >> c))
                px(fb, x + c, y + r);
}

/* The console sends the LCD image the way the VMU's own screen holds it, and the VMU sits upside down in the controller, so
 * the first byte is the bottom-right corner as you look at it. Turn it 180 degrees to draw it the right way up (confirmed on a
 * console: the OpenMenu logo came out rotated without this). Set RX_SCREEN_VMU_ROTATE_180 to 0 to draw the raw image. */
#ifndef RX_SCREEN_VMU_ROTATE_180
#define RX_SCREEN_VMU_ROTATE_180 1
#endif

/* The console's picture, each pixel as a 2x2 square */
static void vmu_image(uint8_t *fb, const uint8_t *bmp)
{
    for (int y = 0; y < VMU_H; y++)
        for (int x = 0; x < VMU_W; x++)
        {
#if RX_SCREEN_VMU_ROTATE_180
            int sx = VMU_W - 1 - x, sy = VMU_H - 1 - y;     /* screen (x, y) shows source pixel (sx, sy) */
#else
            int sx = x, sy = y;
#endif
            if ((bmp[sy * VMU_STRIDE + (sx >> 3)] >> (7 - (sx & 7))) & 1u)
                for (int dy = 0; dy < VMU_SCALE; dy++)
                    for (int dx = 0; dx < VMU_SCALE; dx++)
                        px(fb, x * VMU_SCALE + dx, y * VMU_SCALE + dy);
        }
}

/* A line of text centred on `cx`, each pixel `k` x `k` */
static void letters(uint8_t *fb, int cx, int y, const char *t, int k)
{
    int x = cx - ((int)strlen(t) * 6 - 1) * k / 2;
    for (; *t; t++, x += 6 * k)
        for (unsigned i = 0; i < sizeof(k_letters) / sizeof(k_letters[0]); i++)
            if (k_letters[i].c == *t)
                for (int r = 0; r < 7 * k; r++)
                    for (int c = 0; c < 5 * k; c++)
                        if (k_letters[i].row[r / k] >> (4 - c / k) & 1u)
                            px(fb, x + c, y + r);
}

void rx_screen_render(const rx_screen_view_t *v, uint8_t fb[RX_SCREEN_BYTES])
{
    memset(fb, 0, RX_SCREEN_BYTES);

    if (v->notice != RX_NOTICE_NONE)
    {
        letters(fb, VMU_W, 14, "STICK FIX", 1);
        letters(fb, VMU_W, 30, v->notice == RX_NOTICE_FIX_ON ? "ON" : "OFF", 2);
    }
    else if (v->vmu)
        vmu_image(fb, v->vmu);

    for (int y = 0; y < RX_SCREEN_H; y += 2)
        px(fb, DIV_X, y);
    for (int x = STRIP_X0; x < RX_SCREEN_W; x += 2)
        px(fb, x, HDIV_Y);

    /* controller */
    art(fb, PAD_ICON_X, PAD_ICON_Y, k_pad_icon, ART_ROWS(k_pad_icon));
    if (v->pad == RX_PAD_READY || (v->pad == RX_PAD_LINKING && v->blink_on))
        art(fb, MARK_X, PAD_MARK_Y, k_tick, ART_ROWS(k_tick));
    else if (v->pad == RX_PAD_NONE)
        art(fb, MARK_X, PAD_MARK_Y, k_cross, ART_ROWS(k_cross));

    /* SD card */
    art(fb, SD_ICON_X, SD_ICON_Y, k_sd_icon, ART_ROWS(k_sd_icon));
    switch (v->sd)
    {
    case RX_SD_NONE:    art(fb, MARK_X, SD_MARK_Y, k_cross, ART_ROWS(k_cross)); break;
    case RX_SD_OK:      art(fb, MARK_X, SD_MARK_Y, k_tick, ART_ROWS(k_tick)); break;
    case RX_SD_UNSAVED: art(fb, MARK_X, SD_MARK_Y, k_dot, ART_ROWS(k_dot)); break;
    case RX_SD_WRITING: art(fb, MARK_X, SD_MARK_Y, k_arrow_down, ART_ROWS(k_arrow_down)); break;
    case RX_SD_READING: art(fb, MARK_X, SD_MARK_Y, k_arrow_up, ART_ROWS(k_arrow_up)); break;
    case RX_SD_ERROR:   if (v->blink_on) art(fb, MARK_X, SD_MARK_Y, k_bang, ART_ROWS(k_bang)); break;
    }

    /* bank */
    uint8_t shown = v->switching ? v->next_bank : v->bank;
    if (v->banks_known && shown < 10 && !(v->banks_used >> shown & 1u))
        letters(fb, STRIP_X0 + STRIP_W / 2, LABEL_Y, "EMPTY", 1);       /* in place of "BANK": no saves in this one */
    else
        art(fb, STRIP_X0 + (STRIP_W - 23) / 2, LABEL_Y, k_bank_label, ART_ROWS(k_bank_label));
    if (!v->switching)
        digit(fb, STRIP_X0 + (STRIP_W - RX_DIGIT_W) / 2, DIGIT_Y, v->bank);
    else if (v->blink_on)
        digit(fb, STRIP_X0 + (STRIP_W - RX_DIGIT_W) / 2, DIGIT_Y, v->next_bank);
    for (int b = 0; v->banks_known && b < 10; b++)
    {
        int x = STRIP_X0 + b * 3;
        px(fb, x, USED_Y + 1);
        if (v->banks_used >> b & 1u)
        {
            px(fb, x + 1, USED_Y + 1);
            px(fb, x, USED_Y);
            px(fb, x + 1, USED_Y);
        }
    }
}
