/**
 * st7789.h
 *
 * ST7789V TFT driver for the Pico SDK (RP2040 / RP2350): 4-wire SPI with a separate data/command pin, pixels
 * pushed by DMA so the CPU is free while a rectangle is on the wire.
 *
 * Written for the GMT020-02 "2.0TFTSPI" module (240x320, 7 pins: CS DC RST SDA SCL VCC GND), which has no
 * backlight pin. The init sequence is the generic one used by the Adafruit ST7789 library (which a forum
 * thread reports working on this module); module-specific porch / gamma tuning from the seller's demo code
 * can be applied through the optional `extra_init` hook.
 *
 * Coordinates are in the ROTATED frame: rotation 1 or 3 gives 320x240 landscape.
 */

#ifndef ST7789_H
#define ST7789_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "hardware/spi.h"

struct st7789;

typedef struct {
    spi_inst_t *spi;
    uint        baud_hz;            /* datasheet write cycle is 66 ns (about 15 MHz); raise carefully */
    uint        pin_sck, pin_mosi;  /* module SCL, SDA */
    uint        pin_cs, pin_dc, pin_rst;
    int         pin_bl;             /* -1 = no backlight pin (this module) */
    uint        spi_cpol, spi_cpha; /* 0/0 = mode 0; 1/1 = mode 3. ST7789 samples on the rising edge */
    uint16_t    native_w, native_h; /* 240 x 320 */
    uint8_t     rotation;           /* 0..3, Adafruit convention: 1 and 3 are landscape */
    bool        invert;             /* INVON: most IPS modules need it */
    bool        bgr;                /* set if red and blue look swapped */
    uint16_t    x_offset, y_offset; /* panel offset in the rotated frame (0 for a 240x320 panel) */
    void      (*extra_init)(struct st7789 *t);   /* optional: send seller-specific registers (after SLPOUT) */
} st7789_config_t;

typedef struct st7789 {
    st7789_config_t cfg;
    int      dma_ch;
    uint16_t width, height;         /* size in the rotated frame */
    bool     busy;                  /* a DMA transfer is in flight and CS is still low */
} st7789_t;

/** Defaults for the Dreamwave wiring: SPI1, SCK=GPIO10, MOSI=GPIO11, CS=13, DC=14, RST=15, landscape, 15 MHz. */
void st7789_config_default(st7789_config_t *cfg);

/** Reset and initialise the panel and clear it to black. Returns false on a bad configuration. */
bool st7789_init(st7789_t *t, const st7789_config_t *cfg);

/** Send a command with optional data bytes (usable from extra_init). */
void st7789_cmd(st7789_t *t, uint8_t cmd, const uint8_t *data, size_t n);

/**
 * Write w*h RGB565 pixels (native byte order) to rect (x,y,w,h) in the rotated frame. The buffer is byte-swapped
 * IN PLACE and then sent by DMA; do not touch it until st7789_wait() (or the next call) returns.
 * Waits for any previous transfer first. Returns false if the rect is outside the panel.
 */
bool st7789_write_rect(st7789_t *t, int x, int y, int w, int h, uint16_t *px);

/** True while a DMA transfer is still in progress. */
bool st7789_busy(const st7789_t *t);

/** Block until the current transfer has completely left the SPI pins and CS is released. */
void st7789_wait(st7789_t *t);

/** Fill the whole panel with one colour (native RGB565). Blocking. */
void st7789_fill(st7789_t *t, uint16_t color);

/** Display sleep: sleep=true turns the panel off (the backlight, if wired to a pin, is switched too). */
void st7789_sleep(st7789_t *t, bool sleep);

/** Backlight on/off if a backlight pin is configured; otherwise does nothing. */
void st7789_set_backlight(st7789_t *t, bool on);

#endif /* ST7789_H */
