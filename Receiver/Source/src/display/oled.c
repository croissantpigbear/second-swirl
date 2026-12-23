// oled.c: talks to the SSD1306 or SH1106 over I2C. See oled.h. The status screen uses only oled_init() and oled_write_span();
// the rest is MapleSyrup's and is left out of the firmware when nothing calls it.
#include "oled.h"
#include "config.h"

#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include <string.h>
#include <stdio.h>

// ── SSD1306 Constants ─────────────────────────────────────────────────────────
#define SSD1306_SET_CONTRAST        0x81
#define SSD1306_DISPLAY_ALL_ON_RES  0xA4
#define SSD1306_NORMAL_DISPLAY      0xA6
#define SSD1306_DISPLAY_OFF         0xAE
#define SSD1306_DISPLAY_ON          0xAF
#define SSD1306_SET_DISPLAY_OFFSET  0xD3
#define SSD1306_SET_COM_PINS        0xDA
#define SSD1306_SET_VCOM_DETECT     0xDB
#define SSD1306_SET_DISPLAY_CLK     0xD5
#define SSD1306_SET_PRECHARGE       0xD9
#define SSD1306_SET_MULTIPLEX       0xA8
#define SSD1306_SET_LOW_COLUMN      0x00
#define SSD1306_SET_HIGH_COLUMN     0x10
#define SSD1306_SET_START_LINE      0x40
#define SSD1306_MEMORY_MODE         0x20
#define SSD1306_COLUMN_ADDR         0x21
#define SSD1306_PAGE_ADDR           0x22
#define SSD1306_COM_SCAN_DEC        0xC8
#define SSD1306_SEG_REMAP           0xA1
#define SSD1306_CHARGE_PUMP         0x8D

// ── Framebuffer ───────────────────────────────────────────────────────────────
// 128 columns × 8 pages × 1 byte/column = 1024 bytes
static uint8_t g_fb[OLED_WIDTH * (OLED_HEIGHT / 8)];

// ── 5×7 Font (ASCII 0x20-0x7A) ───────────────────────────────────────────────
// Each character is 5 bytes wide; glyphs are column-major, bit 0 = top.
static const uint8_t k_font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, // ' '
    {0x00,0x00,0x5F,0x00,0x00}, // '!'
    {0x00,0x07,0x00,0x07,0x00}, // '"'
    {0x14,0x7F,0x14,0x7F,0x14}, // '#'
    {0x24,0x2A,0x7F,0x2A,0x12}, // '$'
    {0x23,0x13,0x08,0x64,0x62}, // '%'
    {0x36,0x49,0x55,0x22,0x50}, // '&'
    {0x00,0x05,0x03,0x00,0x00}, // '''
    {0x00,0x1C,0x22,0x41,0x00}, // '('
    {0x00,0x41,0x22,0x1C,0x00}, // ')'
    {0x14,0x08,0x3E,0x08,0x14}, // '*'
    {0x08,0x08,0x3E,0x08,0x08}, // '+'
    {0x00,0x50,0x30,0x00,0x00}, // ','
    {0x08,0x08,0x08,0x08,0x08}, // '-'
    {0x00,0x60,0x60,0x00,0x00}, // '.'
    {0x20,0x10,0x08,0x04,0x02}, // '/'
    {0x3E,0x51,0x49,0x45,0x3E}, // '0'
    {0x00,0x42,0x7F,0x40,0x00}, // '1'
    {0x42,0x61,0x51,0x49,0x46}, // '2'
    {0x21,0x41,0x45,0x4B,0x31}, // '3'
    {0x18,0x14,0x12,0x7F,0x10}, // '4'
    {0x27,0x45,0x45,0x45,0x39}, // '5'
    {0x3C,0x4A,0x49,0x49,0x30}, // '6'
    {0x01,0x71,0x09,0x05,0x03}, // '7'
    {0x36,0x49,0x49,0x49,0x36}, // '8'
    {0x06,0x49,0x49,0x29,0x1E}, // '9'
    {0x00,0x36,0x36,0x00,0x00}, // ':'
    {0x00,0x56,0x36,0x00,0x00}, // ';'
    {0x08,0x14,0x22,0x41,0x00}, // '<'
    {0x14,0x14,0x14,0x14,0x14}, // '='
    {0x00,0x41,0x22,0x14,0x08}, // '>'
    {0x02,0x01,0x51,0x09,0x06}, // '?'
    {0x32,0x49,0x79,0x41,0x3E}, // '@'
    {0x7E,0x11,0x11,0x11,0x7E}, // 'A'
    {0x7F,0x49,0x49,0x49,0x36}, // 'B'
    {0x3E,0x41,0x41,0x41,0x22}, // 'C'
    {0x7F,0x41,0x41,0x22,0x1C}, // 'D'
    {0x7F,0x49,0x49,0x49,0x41}, // 'E'
    {0x7F,0x09,0x09,0x09,0x01}, // 'F'
    {0x3E,0x41,0x49,0x49,0x7A}, // 'G'
    {0x7F,0x08,0x08,0x08,0x7F}, // 'H'
    {0x00,0x41,0x7F,0x41,0x00}, // 'I'
    {0x20,0x40,0x41,0x3F,0x01}, // 'J'
    {0x7F,0x08,0x14,0x22,0x41}, // 'K'
    {0x7F,0x40,0x40,0x40,0x40}, // 'L'
    {0x7F,0x02,0x04,0x02,0x7F}, // 'M'
    {0x7F,0x04,0x08,0x10,0x7F}, // 'N'
    {0x3E,0x41,0x41,0x41,0x3E}, // 'O'
    {0x7F,0x09,0x09,0x09,0x06}, // 'P'
    {0x3E,0x41,0x51,0x21,0x5E}, // 'Q'
    {0x7F,0x09,0x19,0x29,0x46}, // 'R'
    {0x46,0x49,0x49,0x49,0x31}, // 'S'
    {0x01,0x01,0x7F,0x01,0x01}, // 'T'
    {0x3F,0x40,0x40,0x40,0x3F}, // 'U'
    {0x1F,0x20,0x40,0x20,0x1F}, // 'V'
    {0x3F,0x40,0x38,0x40,0x3F}, // 'W'
    {0x63,0x14,0x08,0x14,0x63}, // 'X'
    {0x07,0x08,0x70,0x08,0x07}, // 'Y'
    {0x61,0x51,0x49,0x45,0x43}, // 'Z'
    {0x00,0x7F,0x41,0x41,0x00}, // '['
    {0x02,0x04,0x08,0x10,0x20}, // '\'
    {0x00,0x41,0x41,0x7F,0x00}, // ']'
    {0x04,0x02,0x01,0x02,0x04}, // '^'
    {0x40,0x40,0x40,0x40,0x40}, // '_'
    {0x00,0x01,0x02,0x04,0x00}, // '`'
    {0x20,0x54,0x54,0x54,0x78}, // 'a'
    {0x7F,0x48,0x44,0x44,0x38}, // 'b'
    {0x38,0x44,0x44,0x44,0x20}, // 'c'
    {0x38,0x44,0x44,0x48,0x7F}, // 'd'
    {0x38,0x54,0x54,0x54,0x18}, // 'e'
    {0x08,0x7E,0x09,0x01,0x02}, // 'f'
    {0x0C,0x52,0x52,0x52,0x3E}, // 'g'
    {0x7F,0x08,0x04,0x04,0x78}, // 'h'
    {0x00,0x44,0x7D,0x40,0x00}, // 'i'
    {0x20,0x40,0x44,0x3D,0x00}, // 'j'
    {0x7F,0x10,0x28,0x44,0x00}, // 'k'
    {0x00,0x41,0x7F,0x40,0x00}, // 'l'
    {0x7C,0x04,0x18,0x04,0x78}, // 'm'
    {0x7C,0x08,0x04,0x04,0x78}, // 'n'
    {0x38,0x44,0x44,0x44,0x38}, // 'o'
    {0x7C,0x14,0x14,0x14,0x08}, // 'p'
    {0x08,0x14,0x14,0x18,0x7C}, // 'q'
    {0x7C,0x08,0x04,0x04,0x08}, // 'r'
    {0x48,0x54,0x54,0x54,0x20}, // 's'
    {0x04,0x3F,0x44,0x40,0x20}, // 't'
    {0x3C,0x40,0x40,0x20,0x7C}, // 'u'
    {0x1C,0x20,0x40,0x20,0x1C}, // 'v'
    {0x3C,0x40,0x30,0x40,0x3C}, // 'w'
    {0x44,0x28,0x10,0x28,0x44}, // 'x'
    {0x0C,0x50,0x50,0x50,0x3C}, // 'y'
    {0x44,0x64,0x54,0x4C,0x44}, // 'z'
};

// ── Low-level I2C helpers ─────────────────────────────────────────────────────
// Every write has a time limit. The screen shares core 1's loop with the saves, so a stuck I2C bus must never hold it up.
#define OLED_TIMEOUT_US 10000

static bool s_ok;           // the screen answered the last thing we sent

bool oled_ready(void) { return s_ok; }

static void send(const uint8_t *buf, size_t n) {
    if (s_ok && i2c_write_timeout_us(OLED_I2C, OLED_I2C_ADDR, buf, n, false, OLED_TIMEOUT_US) != (int)n) s_ok = false;
}

static void ssd1306_cmd(uint8_t cmd) {
    uint8_t buf[2] = { 0x00, cmd };
    send(buf, 2);
}

static void ssd1306_data(const uint8_t *data, uint16_t len) {
    // Control byte 0x40 = data stream. It must go in the SAME transfer as the data: a second write starts
    // with a repeated START and the address again, and the controller then reads the first pixel byte as a control byte.
    // The column/page pointer carries over between transfers, so long writes go out in 128-byte chunks.
    uint8_t buf[1 + 128];
    buf[0] = 0x40;
    while (len) {
        uint16_t n = len > 128 ? 128 : len;
        memcpy(buf + 1, data, n);
        send(buf, (size_t)n + 1);
        data += n;
        len -= n;
    }
}

// A screen cut off in the middle of a byte can go on holding the data line low. Up to nine clock pulses let it finish. The
// pins are only pulled low or let go, never driven high.
static void bus_unblock(void) {
    gpio_init(PIN_OLED_SDA);
    gpio_init(PIN_OLED_SCL);
    gpio_pull_up(PIN_OLED_SDA);
    gpio_pull_up(PIN_OLED_SCL);
    busy_wait_us(10);
    for (int i = 0; i < 9 && !gpio_get(PIN_OLED_SDA); i++) {
        gpio_put(PIN_OLED_SCL, 0);
        gpio_set_dir(PIN_OLED_SCL, GPIO_OUT);
        busy_wait_us(5);
        gpio_set_dir(PIN_OLED_SCL, GPIO_IN);
        busy_wait_us(5);
    }
}

// ── Flush framebuffer to display ──────────────────────────────────────────────
#if OLED_SH1106
// SH1106: page-addressed GRAM (no horizontal-addressing mode).
// The controller has 132 columns internally; the visible 128 start at column 2.
#define SH1106_COL_OFFSET 2

static void flush(void) {
    uint8_t pages = OLED_HEIGHT / 8;
    for (uint8_t p = 0; p < pages; p++) {
        // Set page address
        ssd1306_cmd(0xB0 | p);
        // Set column address (lower nibble, upper nibble) with 2-pixel offset
        ssd1306_cmd(SSD1306_SET_LOW_COLUMN  | (SH1106_COL_OFFSET & 0x0F));
        ssd1306_cmd(SSD1306_SET_HIGH_COLUMN | (SH1106_COL_OFFSET >> 4));
        // Write one full page (128 bytes)
        ssd1306_data(g_fb + (p * OLED_WIDTH), OLED_WIDTH);
    }
}
#else
// SSD1306: horizontal addressing mode — stream entire framebuffer in one shot.
static void flush(void) {
    ssd1306_cmd(SSD1306_COLUMN_ADDR); ssd1306_cmd(0); ssd1306_cmd(OLED_WIDTH - 1);
    ssd1306_cmd(SSD1306_PAGE_ADDR);   ssd1306_cmd(0); ssd1306_cmd((OLED_HEIGHT / 8) - 1);
    ssd1306_data(g_fb, sizeof(g_fb));
}
#endif

// ── Public API ────────────────────────────────────────────────────────────────
bool oled_init(void) {
    bus_unblock();
    i2c_init(OLED_I2C, 400000);
    gpio_set_function(PIN_OLED_SDA, GPIO_FUNC_I2C);
    gpio_set_function(PIN_OLED_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(PIN_OLED_SDA);
    gpio_pull_up(PIN_OLED_SCL);

    sleep_ms(10);

    s_ok = true;                                    // until it fails to answer
    ssd1306_cmd(SSD1306_DISPLAY_OFF);
    if (!s_ok) return false;                        // nothing there
    ssd1306_cmd(SSD1306_SET_DISPLAY_CLK);    ssd1306_cmd(0x80);
    ssd1306_cmd(SSD1306_SET_MULTIPLEX);      ssd1306_cmd(OLED_HEIGHT - 1);
    ssd1306_cmd(SSD1306_SET_DISPLAY_OFFSET); ssd1306_cmd(0x00);
    ssd1306_cmd(SSD1306_SET_START_LINE | 0x00);
    ssd1306_cmd(SSD1306_CHARGE_PUMP);        ssd1306_cmd(0x14);  // internal VCC
#if !OLED_SH1106
    // SSD1306 only: set horizontal addressing mode.
    // SH1106 does not support this command and ignores it, but omitting is cleaner.
    ssd1306_cmd(SSD1306_MEMORY_MODE);        ssd1306_cmd(0x00);
#endif
    ssd1306_cmd(SSD1306_SEG_REMAP);
    ssd1306_cmd(SSD1306_COM_SCAN_DEC);
    ssd1306_cmd(SSD1306_SET_COM_PINS);       ssd1306_cmd(0x12);
    ssd1306_cmd(SSD1306_SET_CONTRAST);       ssd1306_cmd(0xCF);
    ssd1306_cmd(SSD1306_SET_PRECHARGE);      ssd1306_cmd(0xF1);
    ssd1306_cmd(SSD1306_SET_VCOM_DETECT);    ssd1306_cmd(0x40);
    ssd1306_cmd(SSD1306_DISPLAY_ALL_ON_RES);
    ssd1306_cmd(SSD1306_NORMAL_DISPLAY);
    ssd1306_cmd(SSD1306_DISPLAY_ON);

    memset(g_fb, 0, sizeof(g_fb));
    flush();
    if (s_ok) printf("[oled] init ok (%s)\n", OLED_SH1106 ? "SH1106" : "SSD1306");
    return s_ok;
}

void oled_clear(void) {
    memset(g_fb, 0, sizeof(g_fb));
    flush();
}

// The VMU LCD is 48×32, 1bpp, row-major MSB-first (192 bytes).
// Centre it on the 128×64 display: x_offset=40, y_offset=1 page (8px).
void oled_show_vmu(const uint8_t *vmu_pixels) {
    // Clear framebuffer (keep bottom status row)
    memset(g_fb, 0, OLED_WIDTH * 4);  // pages 0-3 = rows 0-31 (offset by 1 page)

    // x centre offset: (128 - 48) / 2 = 40 pixels = 5 bytes
    const int x_off = 40;  // pixel offset
    const int page_off = 1; // start at page 1 (row 8)

    // VMU is row-major; SSD1306 framebuffer is page (column-major) format.
    // Convert: for each row r (0-31), for each column c (0-47):
    //   vmu bit: byte = r*6 + c/8, bit = 7-(c%8)
    //   fb  bit: page = page_off + r/8, col = x_off+c, bit = r%8
    for (int r = 0; r < 32; r++) {
        for (int c = 0; c < 48; c++) {
            int vmu_byte = r * 6 + c / 8;
            int vmu_bit  = 7 - (c % 8);
            int pixel    = (vmu_pixels[vmu_byte] >> vmu_bit) & 1;

            int fb_page  = page_off + r / 8;
            int fb_col   = x_off + c;
            int fb_bit   = r % 8;

            if (pixel)
                g_fb[fb_page * OLED_WIDTH + fb_col] |=  (1u << fb_bit);
            else
                g_fb[fb_page * OLED_WIDTH + fb_col] &= ~(1u << fb_bit);
        }
    }
    flush();
}

// Write `len` bytes of one page (8 pixel rows), starting at column `col`, and keep the framebuffer in step.
bool oled_write_span(uint8_t page, uint8_t col, const uint8_t *data, uint8_t len) {
    if (page >= OLED_HEIGHT / 8 || col >= OLED_WIDTH || len == 0) return true;
    if (len > OLED_WIDTH - col) len = (uint8_t)(OLED_WIDTH - col);
#if OLED_SH1106
    uint8_t c = (uint8_t)(col + SH1106_COL_OFFSET);
    ssd1306_cmd(0xB0 | page);
    ssd1306_cmd(SSD1306_SET_LOW_COLUMN  | (c & 0x0F));
    ssd1306_cmd(SSD1306_SET_HIGH_COLUMN | (c >> 4));
#else
    ssd1306_cmd(SSD1306_COLUMN_ADDR); ssd1306_cmd(col);  ssd1306_cmd((uint8_t)(col + len - 1));
    ssd1306_cmd(SSD1306_PAGE_ADDR);   ssd1306_cmd(page); ssd1306_cmd(page);
#endif
    ssd1306_data(data, len);
    memcpy(g_fb + page * OLED_WIDTH + col, data, len);
    return s_ok;
}

const uint8_t *oled_glyph(char ch) {
    if (ch < 0x20 || (size_t)(ch - 0x20) >= sizeof(k_font5x7) / sizeof(k_font5x7[0])) ch = '?';
    return k_font5x7[ch - 0x20];
}

void oled_show_status(const char *text) {
    // Draw text on the last page (row 56-63) starting at column 0.
    int page = 7;
    int col  = 0;
    for (int i = 0; text[i] && col + 5 <= OLED_WIDTH; i++) {
        uint8_t ch = (uint8_t)text[i];
        const uint8_t *glyph = oled_glyph((char)ch);
        for (int x = 0; x < 5; x++)
            g_fb[page * OLED_WIDTH + col + x] = glyph[x];
        g_fb[page * OLED_WIDTH + col + 5] = 0x00;   // spacing
        col += 6;
    }
    flush();
}
