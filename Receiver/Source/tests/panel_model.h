/* A model of an SSD1306 or SH1106 on I2C, as seen through i2c_write_blocking(). Each call is one transfer: START (or a
 * repeated START), the address, then bytes, and the first byte is always a control byte, as on the real chips. Command
 * arguments carry over between transfers. Both addressing modes of the SSD1306 are modelled; the SH1106 only has page
 * addressing and 132 columns, of which 2..129 are visible. */
#ifndef PANEL_MODEL_H
#define PANEL_MODEL_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum { PANEL_SSD1306, PANEL_SH1106 } panel_kind_t;

extern bool panel_unplugged;             /* no answer to anything */
void panel_reset(panel_kind_t kind);             /* power-on: RAM full of noise */
void panel_visible(uint8_t out[1024]);           /* the 128x64 visible area, page format */
int  panel_pixel(int x, int y);

extern long panel_transfers, panel_bytes, panel_data_bytes, panel_bad_addr;
#endif
