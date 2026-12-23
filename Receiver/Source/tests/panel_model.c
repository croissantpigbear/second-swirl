#include "panel_model.h"
#include "hardware/i2c.h"
#include <string.h>
#include <stdlib.h>

i2c_inst_t host_i2c0 = { 0 };
long panel_transfers, panel_bytes, panel_data_bytes, panel_bad_addr;

static panel_kind_t kind;
static uint8_t ram[8][132];
static int mode;                    /* SSD1306: 0 horizontal, 1 vertical, 2 page (reset value) */
static int col, page, col_lo, col_hi, page_lo, page_hi;
static uint8_t pending_cmd;
static int pending_args, arg_i;
static uint8_t args[4];

void panel_reset(panel_kind_t k)
{
    kind = k;
    srand(1234);
    for (int p = 0; p < 8; p++) for (int c = 0; c < 132; c++) ram[p][c] = (uint8_t)rand();
    mode = 2; col = page = 0; col_lo = 0; col_hi = 127; page_lo = 0; page_hi = 7;
    pending_args = 0; panel_transfers = panel_bytes = panel_data_bytes = panel_bad_addr = 0;
}

unsigned i2c_init(i2c_inst_t *i2c, unsigned baud) { (void)i2c; return baud; }

static int nargs(uint8_t c)
{
    if (kind == PANEL_SH1106)
        switch (c) { case 0x81: case 0xA8: case 0xD3: case 0xD5: case 0xD9: case 0xDA: case 0xDB: case 0xAD: return 1; default: return 0; }
    switch (c)
    {
    case 0x20: case 0x81: case 0x8D: case 0xA8: case 0xD3: case 0xD5: case 0xD9: case 0xDA: case 0xDB: return 1;
    case 0x21: case 0x22: return 2;
    default: return 0;
    }
}

static void finish_cmd(void)
{
    uint8_t c = pending_cmd;
    if (kind == PANEL_SSD1306)
    {
        if (c == 0x20) mode = args[0] & 3;
        if (c == 0x21) { col_lo = args[0] & 127; col_hi = args[1] & 127; col = col_lo; }
        if (c == 0x22) { page_lo = args[0] & 7; page_hi = args[1] & 7; page = page_lo; }
    }
}

static void command(uint8_t b)
{
    if (pending_args) { args[arg_i++] = b; if (--pending_args == 0) finish_cmd(); return; }
    pending_cmd = b; arg_i = 0;
    pending_args = nargs(b);
    if (pending_args) return;
    if (b >= 0xB0 && b <= 0xB7) page = b & 7;                          /* page mode: page address */
    else if (b <= 0x0F) col = (col & 0xF0) | b;                         /* page mode: column low nibble */
    else if (b >= 0x10 && b <= 0x1F) col = (col & 0x0F) | ((b & 0x0F) << 4);
}

static void data(uint8_t b)
{
    panel_data_bytes++;
    int width = kind == PANEL_SH1106 ? 132 : 128;
    if (page < 8 && col < width) ram[page][col] = b;
    if (kind == PANEL_SSD1306 && mode == 0)
    {
        if (++col > col_hi) { col = col_lo; if (++page > page_hi) page = page_lo; }
    }
    else if (kind == PANEL_SSD1306 && mode == 2)
    {
        if (++col > col_hi) col = col_lo;
    }
    else if (col < width - 1) col++;
}

bool panel_unplugged;
int i2c_write_timeout_us(i2c_inst_t *i2c, uint8_t addr, const uint8_t *src, size_t len, bool nostop, unsigned timeout_us)
{
    (void)timeout_us;
    if (panel_unplugged) { panel_transfers++; return -1; }
    (void)i2c; (void)nostop;    /* with or without a STOP, the next call starts with (repeated) START + address */
    panel_transfers++;
    panel_bytes += (long)len;
    if (addr != 0x3C) { panel_bad_addr++; return -1; }
    size_t i = 0;
    while (i < len)
    {
        uint8_t ctl = src[i++];
        bool co = ctl & 0x80, dc = ctl & 0x40;
        if (co)
        {
            if (i < len) { if (dc) data(src[i]); else command(src[i]); i++; }
            continue;
        }
        for (; i < len; i++) { if (dc) data(src[i]); else command(src[i]); }
    }
    return (int)len;
}

void panel_visible(uint8_t out[1024])
{
    int off = kind == PANEL_SH1106 ? 2 : 0;
    for (int p = 0; p < 8; p++) memcpy(out + p * 128, &ram[p][off], 128);
}
int panel_pixel(int x, int y)
{
    int off = kind == PANEL_SH1106 ? 2 : 0;
    return (ram[y >> 3][x + off] >> (y & 7)) & 1;
}
