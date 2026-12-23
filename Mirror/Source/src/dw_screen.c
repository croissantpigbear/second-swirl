/**
 * dw_screen.c: see dw_screen.h.
 *
 * The rest of the firmware calls the same three functions (init, task, vmu) whatever screen is fitted. The build option
 * DW_DISPLAY picks which of the three sets at the bottom of this file is compiled.
 */

#include <stdbool.h>
#include "dw_screen.h"
#include "dw_button.h"
#include "dw_link.h"

#ifndef DW_SCREEN_VMU_ROTATE_180
#define DW_SCREEN_VMU_ROTATE_180 1
#endif

#define VMU_BYTES 192

/* Reverse the 8 pixels in a byte: swap halves, then pairs, then neighbours */
static uint8_t rev8(uint8_t b)
{
    b = (uint8_t)((b & 0xF0) >> 4 | (b & 0x0F) << 4);
    b = (uint8_t)((b & 0xCC) >> 2 | (b & 0x33) << 2);
    b = (uint8_t)((b & 0xAA) >> 1 | (b & 0x55) << 1);
    return b;
}

/* 48 pixels is a whole number of bytes, so turning the picture 180 degrees is just reading it backwards. */
void dw_screen_rotate180(const uint8_t *in, uint8_t *out)
{
    for (int i = 0; i < VMU_BYTES; i++)
        out[i] = rev8(in[VMU_BYTES - 1 - i]);
}

/* The picture the right way up. The result is valid until the next call. */
static const uint8_t *oriented(const uint8_t *in)
{
#if DW_SCREEN_VMU_ROTATE_180
    static uint8_t buf[VMU_BYTES];
    dw_screen_rotate180(in, buf);
    return buf;
#else
    return in;
#endif
}

/* ---- the buttons (dw_button.h): screen view, bank +, bank - ---- */

#include "pico/stdlib.h"

static dw_button_t s_button, s_bank_next, s_bank_prev;

/* The button pulls the pin to GND, and the Pico's own pull-up holds it high otherwise */
static void button_pin_init(unsigned pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

static void button_init(void)
{
    button_pin_init(DW_BUTTON_PIN);
    button_pin_init(DW_BUTTON_BANK_NEXT_PIN);
    button_pin_init(DW_BUTTON_BANK_PREV_PIN);
}

/* Screen button tap: `on_short` (the view switch; NULL with one screen layout). Bank buttons: on press, once. */
static void button_task(void (*on_short)(void))
{
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (dw_button_update(&s_button, !gpio_get(DW_BUTTON_PIN), now) == DW_BUTTON_SHORT && on_short)
        on_short();
    if (dw_button_update(&s_bank_next, !gpio_get(DW_BUTTON_BANK_NEXT_PIN), now) == DW_BUTTON_DOWN)
        dw_link_send(DW_LINK_CMD_NEXT_BANK);
    if (dw_button_update(&s_bank_prev, !gpio_get(DW_BUTTON_BANK_PREV_PIN), now) == DW_BUTTON_DOWN)
        dw_link_send(DW_LINK_CMD_PREV_BANK);
}

#if defined(DW_DISPLAY_SSD1306)

#include "display/ssd1306/dw_display.h"

/* OLED: a tap switches between the receiver's screen and the controller view */
static void toggle_view(void)
{
    dw_view_t v = dw_display_view() == DW_VIEW_CONTROLLER ? DW_VIEW_RECEIVER : DW_VIEW_CONTROLLER;
    dw_link_set_pad_stream(v == DW_VIEW_CONTROLLER);    // the receiver streams the controller state only while it is shown
    dw_display_set_view(v);
}

void dw_screen_init(void)                  { button_init(); dw_display_init(); }
void dw_screen_task(void)                  { button_task(toggle_view); dw_display_task(); }
void dw_screen_vmu(const uint8_t *bmp)     { (void)bmp; (void)oriented; }  /* the receiver view takes it from dw_link */

#elif defined(DW_DISPLAY_ST7789)

#include "display/st7789/dw_tft.h"
#include "dw_vmu_static_data.h"
#include "dw_config.h"

static dw_tft_t s_tft;          /* ~58 KB, nearly all of it the two drawing buffers */
static bool s_ok;               /* the panel was set up. It can't answer, so this doesn't prove one is connected */

/* The Second Swirl logo, shown until a game draws and again whenever the receiver link is lost.
 * The array is a VMU block write: 8 header bytes, then the image. */
static void show_logo(void) { dw_tft_set_vmu_image(&s_tft, oriented(vmu_static_dw_logo + 8)); }

void dw_screen_init(void)
{
    button_init();
    st7789_config_t cfg;
    st7789_config_default(&cfg);
    cfg.rotation = DW_TFT_ROTATION;                 /* 2/0 portrait (pins top/bottom), 1/3 landscape (dw_config.h) */
    s_ok = dw_tft_init(&s_tft, &cfg);
    if (s_ok)
    {
        dw_ui_set_portrait(&s_tft.ui, (DW_TFT_ROTATION & 1) == 0);
        show_logo();
    }
}

/* The screen button: the main screen or the controller view. The receiver streams the controller state only while
 * the controller view is showing. */
static void toggle_view(void)
{
    if (!s_ok)
        return;
    bool on = !s_tft.ui.controller_view;
    dw_link_set_pad_stream(on);
    dw_ui_set_controller_view(&s_tft.ui, on);
}

void dw_screen_task(void)
{
    button_task(toggle_view);
    if (!s_ok)
        return;
    static bool linked;
    bool now_linked = dw_link_connected();
    if (linked && !now_linked)
        show_logo();            /* the last game picture would otherwise stay up with no receiver */
    linked = now_linked;
    dw_tft_collect_local(&s_tft);
    dw_tft_task(&s_tft);
}

void dw_screen_vmu(const uint8_t *bmp)
{
    if (s_ok)
        dw_tft_set_vmu_image(&s_tft, oriented(bmp));
}

#else   /* no screen */

void dw_screen_init(void)                  { button_init(); }
void dw_screen_task(void)                  { button_task(NULL); }
void dw_screen_vmu(const uint8_t *bmp)     { (void)bmp; (void)oriented; }

#endif
