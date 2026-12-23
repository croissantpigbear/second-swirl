/**
 * st7789.c
 *
 * ST7789V driver. See st7789.h.
 *
 * Talking to the panel: CS low selects it, DC low means the byte is a command and DC high that it is data. To draw, name a
 * rectangle (CASET = its columns, RASET = its rows), send RAMWR, then the pixels row by row. The panel keeps the picture
 * itself, so only what changes needs sending.
 */

#include <string.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "hardware/dma.h"

#include "st7789.h"

/* ST7789 commands */
#define CMD_SWRESET 0x01
#define CMD_SLPIN   0x10
#define CMD_SLPOUT  0x11
#define CMD_NORON   0x13
#define CMD_INVOFF  0x20
#define CMD_INVON   0x21
#define CMD_DISPOFF 0x28
#define CMD_DISPON  0x29
#define CMD_CASET   0x2A
#define CMD_RASET   0x2B
#define CMD_RAMWR   0x2C
#define CMD_MADCTL  0x36
#define CMD_COLMOD  0x3A

/* MADCTL turns the picture inside the panel: mirror rows, mirror columns, swap rows and columns */
#define MADCTL_MY   0x80
#define MADCTL_MX   0x40
#define MADCTL_MV   0x20
#define MADCTL_BGR  0x08

void st7789_config_default(st7789_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->spi = spi1;
    cfg->baud_hz = 15 * 1000 * 1000;
    cfg->pin_sck = 10;
    cfg->pin_mosi = 11;
    cfg->pin_cs = 13;
    cfg->pin_dc = 14;
    cfg->pin_rst = 15;
    cfg->pin_bl = -1;
    cfg->spi_cpol = 0;
    cfg->spi_cpha = 0;
    cfg->native_w = 240;
    cfg->native_h = 320;
    cfg->rotation = 1;
    cfg->invert = true;
    cfg->bgr = false;
}

/* ---------------------------------------------------------------- low level */

static inline void cs_low(st7789_t *t)  { gpio_put(t->cfg.pin_cs, 0); }
static inline void cs_high(st7789_t *t) { gpio_put(t->cfg.pin_cs, 1); }

static void write_bytes(st7789_t *t, const uint8_t *d, size_t n)
{
    spi_write_blocking(t->cfg.spi, d, n);       /* returns after the last bit has been shifted out */
}

void st7789_cmd(st7789_t *t, uint8_t cmd, const uint8_t *data, size_t n)
{
    st7789_wait(t);
    cs_low(t);
    gpio_put(t->cfg.pin_dc, 0);
    write_bytes(t, &cmd, 1);
    if (n)
    {
        gpio_put(t->cfg.pin_dc, 1);
        write_bytes(t, data, n);
    }
    cs_high(t);
}

/* The MADCTL value for each way of mounting the panel */
static uint8_t madctl_for(const st7789_config_t *c)
{
    uint8_t m;
    switch (c->rotation & 3)
    {
        case 0:  m = MADCTL_MX | MADCTL_MY; break;      /* portrait, header pins at the bottom */
        case 1:  m = MADCTL_MY | MADCTL_MV; break;      /* landscape, pins on the right */
        case 2:  m = 0;                     break;      /* portrait, pins at the top */
        default: m = MADCTL_MX | MADCTL_MV; break;      /* landscape, pins on the left */
    }
    return (uint8_t)(m | (c->bgr ? MADCTL_BGR : 0));
}

/* Name the rectangle the next pixels go to (both corners included) */
static void set_window(st7789_t *t, int x0, int y0, int x1, int y1)
{
    x0 += t->cfg.x_offset; x1 += t->cfg.x_offset;
    y0 += t->cfg.y_offset; y1 += t->cfg.y_offset;
    uint8_t col[4] = { (uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1 };
    uint8_t row[4] = { (uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1 };
    st7789_cmd(t, CMD_CASET, col, 4);
    st7789_cmd(t, CMD_RASET, row, 4);
}

/* ---------------------------------------------------------------- public API */

bool st7789_init(st7789_t *t, const st7789_config_t *cfg)
{
    if (!cfg || !cfg->spi || cfg->native_w == 0 || cfg->native_h == 0)
        return false;

    memset(t, 0, sizeof(*t));
    t->cfg = *cfg;
    bool landscape = (cfg->rotation & 1) != 0;
    t->width  = landscape ? cfg->native_h : cfg->native_w;
    t->height = landscape ? cfg->native_w : cfg->native_h;

    /* pins */
    spi_init(cfg->spi, cfg->baud_hz);
    spi_set_format(cfg->spi, 8, (spi_cpol_t)cfg->spi_cpol, (spi_cpha_t)cfg->spi_cpha, SPI_MSB_FIRST);
    gpio_set_function(cfg->pin_sck, GPIO_FUNC_SPI);
    gpio_set_function(cfg->pin_mosi, GPIO_FUNC_SPI);
    const uint outs[3] = { cfg->pin_cs, cfg->pin_dc, cfg->pin_rst };
    for (int i = 0; i < 3; i++)
    {
        gpio_init(outs[i]);
        gpio_set_dir(outs[i], GPIO_OUT);
    }
    gpio_put(cfg->pin_cs, 1);
    gpio_put(cfg->pin_dc, 1);
    gpio_put(cfg->pin_rst, 1);
    if (cfg->pin_bl >= 0)
    {
        gpio_init((uint)cfg->pin_bl);
        gpio_set_dir((uint)cfg->pin_bl, GPIO_OUT);
        gpio_put((uint)cfg->pin_bl, 0);
    }

    /* DMA: byte-wide writes into the SPI data register, paced by the SPI TX request */
    t->dma_ch = (int)dma_claim_unused_channel(true);
    dma_channel_config dc = dma_channel_get_default_config((uint)t->dma_ch);
    channel_config_set_transfer_data_size(&dc, DMA_SIZE_8);
    channel_config_set_dreq(&dc, spi_get_dreq(cfg->spi, true));
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);
    dma_channel_set_config((uint)t->dma_ch, &dc, false);

    /* hardware reset, then the generic ST7789 bring-up */
    gpio_put(cfg->pin_rst, 1); sleep_ms(10);
    gpio_put(cfg->pin_rst, 0); sleep_ms(20);
    gpio_put(cfg->pin_rst, 1); sleep_ms(120);

    /* The waits are the ones the panel's datasheet and common libraries ask for */
    st7789_cmd(t, CMD_SWRESET, NULL, 0);            sleep_ms(150);
    st7789_cmd(t, CMD_SLPOUT, NULL, 0);             sleep_ms(120);
    const uint8_t colmod = 0x55;                    /* 16 bits per pixel (RGB565) */
    st7789_cmd(t, CMD_COLMOD, &colmod, 1);          sleep_ms(10);
    const uint8_t madctl = madctl_for(cfg);
    st7789_cmd(t, CMD_MADCTL, &madctl, 1);
    if (cfg->extra_init)
        cfg->extra_init(t);
    st7789_cmd(t, cfg->invert ? CMD_INVON : CMD_INVOFF, NULL, 0);   sleep_ms(10);
    st7789_cmd(t, CMD_NORON, NULL, 0);              sleep_ms(10);

    st7789_fill(t, 0x0000);                         /* black before the panel is switched on */
    st7789_cmd(t, CMD_DISPON, NULL, 0);             sleep_ms(120);
    return true;
}

bool st7789_busy(const st7789_t *t)
{
    return t->busy && dma_channel_is_busy((uint)t->dma_ch);
}

void st7789_wait(st7789_t *t)
{
    if (!t->busy)
        return;
    dma_channel_wait_for_finish_blocking((uint)t->dma_ch);
    while (spi_is_busy(t->cfg.spi))                 /* the FIFO may still be shifting after DMA is done */
        tight_loop_contents();
    cs_high(t);
    t->busy = false;
}

bool st7789_write_rect(st7789_t *t, int x, int y, int w, int h, uint16_t *px)
{
    if (!px || w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > t->width || y + h > t->height)
        return false;

    st7789_wait(t);
    set_window(t, x, y, x + w - 1, y + h - 1);

    size_t n = (size_t)w * (size_t)h;
    for (size_t i = 0; i < n; i++)                  /* the panel wants the high byte first */
        px[i] = __builtin_bswap16(px[i]);

    cs_low(t);
    gpio_put(t->cfg.pin_dc, 0);
    const uint8_t ram = CMD_RAMWR;
    write_bytes(t, &ram, 1);
    gpio_put(t->cfg.pin_dc, 1);                     /* CS stays low for the whole pixel burst */

    t->busy = true;
    dma_channel_set_read_addr((uint)t->dma_ch, px, false);
    dma_channel_set_write_addr((uint)t->dma_ch, &spi_get_hw(t->cfg.spi)->dr, false);
    dma_channel_set_trans_count((uint)t->dma_ch, (uint32_t)(n * 2), true);
    return true;
}

void st7789_fill(st7789_t *t, uint16_t color)
{
    st7789_wait(t);
    set_window(t, 0, 0, t->width - 1, t->height - 1);

    uint8_t chunk[128];
    for (size_t i = 0; i < sizeof(chunk); i += 2)
    {
        chunk[i] = (uint8_t)(color >> 8);
        chunk[i + 1] = (uint8_t)color;
    }
    cs_low(t);
    gpio_put(t->cfg.pin_dc, 0);
    const uint8_t ram = CMD_RAMWR;
    write_bytes(t, &ram, 1);
    gpio_put(t->cfg.pin_dc, 1);
    size_t total = (size_t)t->width * t->height * 2;
    for (size_t sent = 0; sent < total; sent += sizeof(chunk))
        write_bytes(t, chunk, (total - sent) < sizeof(chunk) ? (total - sent) : sizeof(chunk));
    cs_high(t);
}

void st7789_sleep(st7789_t *t, bool sleep)
{
    if (sleep)
    {
        st7789_cmd(t, CMD_DISPOFF, NULL, 0);
        st7789_cmd(t, CMD_SLPIN, NULL, 0);
        st7789_set_backlight(t, false);
    }
    else
    {
        st7789_cmd(t, CMD_SLPOUT, NULL, 0);     sleep_ms(120);
        st7789_cmd(t, CMD_DISPON, NULL, 0);
        st7789_set_backlight(t, true);
    }
}

void st7789_set_backlight(st7789_t *t, bool on)
{
    if (t->cfg.pin_bl >= 0)
        gpio_put((uint)t->cfg.pin_bl, on);
}
