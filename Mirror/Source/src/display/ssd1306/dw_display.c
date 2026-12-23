/**
 * dw_display.c
 *
 * SSD1306 128x64 I2C display driver for Dreamwave.
 *
 * How it draws: everything goes into `fb`, a copy of the screen in memory. Whoever changes it marks the rectangle it
 * touched as "dirty", and dw_display_task() sends that part to the panel, one 8-pixel-high strip ("page") per call. A whole
 * screen takes about 25 ms over I2C, so sending it in one go would hold up Bluetooth.
 *
 * Two views, switched with the screen button (dw_display_set_view). It starts on the receiver view.
 *
 * Controller view (128x64):
 *   x =  0..95   a large live view of the controller (triggers, stick, d-pad, A/B/X/Y, START)
 *   x = 96..127  status strip, top to bottom:
 *                  y  1..21  Bluetooth icon (solid / blinking / slashed)
 *                  y 23..31  Maple bus status: [main][slot1][slot2], one letter each
 *                  (the screen unit without a pad port shows the C and Z buttons in that row instead)
 *                  y 33..37  empty
 *                  y 38..63  this unit's battery (fuel gauge or VSYS): a gauge and the percentage, "+" while charging
 *
 * Receiver view: exactly what the receiver's own screen shows (VMU picture, its controller and SD card, VMU bank),
 * drawn by the receiver's own code (display/rx_screen_draw.c) from what it sends over the link (dw_link.h).
 *
 * For the first DW_SPLASH_MS it shows the logo and the firmware version instead; a button press skips that. When the unit's
 * battery is low, the controller view says LOW and the receiver view blinks a small battery beside the bank number.
 * If the panel stops answering it is set up again every OLED_RETRY_MS, so a loose wire or a glitch isn't permanent.
 *
 * Everything here runs on core0. Maple state and the controller condition are written by
 * core1; we only read small fields from them for display, so a torn read is harmless.
 */

#include <stdbool.h>
#include <assert.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

#include "dw_display.h"
#include <stdio.h>
#include "dw_link.h"
#include "dw_battery.h"
#include "dw_config.h"
#include "dw_vmu_static_data.h"

#ifndef DW_MAPLE_HOST
#define DW_MAPLE_HOST 0     // 1: a Dreamcast pad is wired to this unit (CMake DW_MAPLE_HOST=ON)
#endif
#include "display/rx_screen_draw.h"
#include "dw_bt_hid.h"
#include "maple.h"
#include "utils.h"

// Owned by main.c / maple.c
extern mp_dreamcast_t * mpb;
extern controller_condition_t cond;

// Wiring: I2C0 on GPIO4 (SDA) / GPIO5 (SCL). Clear of Maple (GPIO16+) and the CYW43 pins.
#define DW_DISPLAY_I2C        i2c0
#define DW_DISPLAY_SDA_PIN    4
#define DW_DISPLAY_SCL_PIN    5
#define DW_DISPLAY_I2C_HZ     400000    // most SSD1306 modules also cope with 1000000
#define OLED_TIMEOUT_US       10000     // for one write; a page takes about 3 ms. Without it a stuck bus would hang the unit
#define OLED_RETRY_MS         3000      // panel not answering: try to set it up again this often
#define DW_DISPLAY_ADDR       0x3C      // some modules use 0x3D

#define OLED_W      128
#define OLED_H      64
#define OLED_PAGES  (OLED_H / 8)

#define VMU_W       48
#define VMU_H       32
#define VMU_STRIDE  (VMU_W / 8)         // 6 bytes per row
#define VMU_SCALE   2

#define VMU_X0      0
#define VMU_X1      (VMU_X0 + VMU_W * VMU_SCALE - 1)    // 95
#define STATUS_X0   (VMU_X1 + 1)                        // 96
#define STATUS_X1   (OLED_W - 1)                        // 127

// ---- Bluetooth icon (drawn 2px wide, so total width is RUNE_W + 1) ----
#define RUNE_W      8
#define RUNE_H      16
#define RUNE_X      (STATUS_X0 + ((STATUS_X1 - STATUS_X0 + 1) - (RUNE_W + 1)) / 2)  // centered
#define RUNE_Y      3
#define BT_AREA_Y0  0
#define BT_AREA_Y1  22

#define BLINK_PAIRING_MS        500
#define BLINK_RECONNECTING_MS   200

// ---- Maple status row: three 9x9 cells ----
#define MAPLE_Y0        23
#define MAPLE_CELL_W    9
#define MAPLE_CELL_H    9
#define MAPLE_X0        (STATUS_X0 + 1)         // 97, 3 cells + 2 gaps = 29px wide
#define MAPLE_CELL_STEP (MAPLE_CELL_W + 1)

// ---- Mini controller view: a small copy that used to be in the status strip and is no longer drawn. Of these sizes only
// TRIG_Y, TRIG_INNER_W, STICK_TRAVEL and CTRL_AREA_* are still used. ----
#define TRIG_Y          33
#define TRIG_W          12
#define TRIG_H          4
#define TRIG_L_X        98
#define TRIG_R_X        114
#define TRIG_INNER_W    (TRIG_W - 2)            // 10 levels

#define PAD_Y           40                      // 3x3 cell grid, cell = 3px + 1px gap
#define DPAD_X          99
#define FACE_X          113

#define STICK_X         98
#define STICK_Y         53
#define STICK_SIZE      11
#define STICK_TRAVEL    6                       // dot is 3x3 inside a 9x9 interior

#define START_X         114
#define START_Y         57
#define START_W         9
#define START_H         3

#define CTRL_AREA_Y0    TRIG_Y
#define CTRL_AREA_Y1    (BAT_Y0 - 1)

// ---- Battery (controller view, bottom of the status strip) ----
#define BAT_Y0          38
#define BAT_Y1          (OLED_H - 1)
#define BAT_X           99                      // body 24x9 at (99,40), nub 2x5 to its right
#define BAT_BODY_Y      40
#define BAT_BODY_W      24
#define BAT_BODY_H      9
#define BAT_TEXT_Y      53
#define CTRL_REFRESH_MS 50                      // cap controller view at 20 Hz to spare the I2C bus

// Some cheap "SSD1306" modules are really SH1106 with a 132 column RAM; if the image is
// shifted by 2 pixels and there's garbage on one edge, set this to 2.
#define COLUMN_OFFSET 0

static uint8_t fb[OLED_PAGES * OLED_W];     // the picture: one byte = 8 pixels below each other, lowest bit at the top
static bool present = false;                // a panel answered, and has not failed since
static uint32_t retry_ms = 0;               // when it was last tried
static bool splash = false;                 // showing the logo and version
static uint32_t splash_ms = 0;              // since when

// Dirty region still to be sent: column range x page range
static bool dirty = false;
static int dirty_x0 = 0, dirty_x1 = 0;
static uint8_t dirty_p0 = 0, dirty_p1 = 0;
static uint8_t next_page = 0;               // the next page of it to send

/* ---------- I2C helpers ---------- */

/* Send commands (at most 15 bytes). False if the panel doesn't acknowledge. */
static bool oled_cmd(const uint8_t *cmds, size_t n)
{
    uint8_t buf[16];
    if (n > sizeof(buf) - 1)
        return false;
    buf[0] = 0x00;                      // control byte: Co=0, D/C#=0 (command)
    memcpy(buf + 1, cmds, n);
    return i2c_write_timeout_us(DW_DISPLAY_I2C, DW_DISPLAY_ADDR, buf, n + 1, false, OLED_TIMEOUT_US) == (int)(n + 1);
}

/* Send picture bytes; the panel puts them side by side from the current position */
static bool oled_data(const uint8_t *data, size_t n)
{
    uint8_t buf[OLED_W + 1];
    if (n > OLED_W)
        return false;
    buf[0] = 0x40;                      // control byte: Co=0, D/C#=1 (data)
    memcpy(buf + 1, data, n);
    return i2c_write_timeout_us(DW_DISPLAY_I2C, DW_DISPLAY_ADDR, buf, n + 1, false, OLED_TIMEOUT_US) == (int)(n + 1);
}

/* ---------- framebuffer helpers ---------- */

/* Add a rectangle (pixels, ends included) to what still has to be sent */
static void mark_dirty(int x0, int x1, int y0, int y1)
{
    uint8_t p0 = (uint8_t)(y0 >> 3);
    uint8_t p1 = (uint8_t)(y1 >> 3);

    if (!dirty)
    {
        dirty_x0 = x0; dirty_x1 = x1;
        dirty_p0 = p0; dirty_p1 = p1;
    }
    else
    {
        if (x0 < dirty_x0) dirty_x0 = x0;
        if (x1 > dirty_x1) dirty_x1 = x1;
        if (p0 < dirty_p0) dirty_p0 = p0;
        if (p1 > dirty_p1) dirty_p1 = p1;
    }
    dirty = true;
    next_page = dirty_p0;   // restart the pass; the merged range covers everything pending
}

static inline void fb_px(int x, int y, bool on)
{
    if (x < 0 || x >= OLED_W || y < 0 || y >= OLED_H)
        return;
    uint8_t mask = (uint8_t)(1u << (y & 7));
    if (on)
        fb[(y >> 3) * OLED_W + x] |= mask;
    else
        fb[(y >> 3) * OLED_W + x] &= (uint8_t)~mask;
}

static void fb_fill_rect(int x, int y, int w, int h, bool on)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            fb_px(xx, yy, on);
}

static void fb_outline_rect(int x, int y, int w, int h)
{
    for (int xx = x; xx < x + w; xx++) { fb_px(xx, y, true); fb_px(xx, y + h - 1, true); }
    for (int yy = y; yy < y + h; yy++) { fb_px(x, yy, true); fb_px(x + w - 1, yy, true); }
}

// Bresenham line, drawn 2px wide (x and x+1) so it reads better on a small OLED
static void fb_line(int x0, int y0, int x1, int y1)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;   // negative abs(dy)
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;

    while (1)
    {
        fb_px(x0, y0, true);
        fb_px(x0 + 1, y0, true);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

// 3x5 font: just the glyphs we need. Each row is 3 bits, bit 2 = leftmost pixel.
static const uint8_t *glyph(char c)
{
    static const uint8_t g_C[5]   = {0b111, 0b100, 0b100, 0b100, 0b111};
    static const uint8_t g_V[5]   = {0b101, 0b101, 0b101, 0b101, 0b010};
    static const uint8_t g_R[5]   = {0b110, 0b101, 0b110, 0b101, 0b101};
    static const uint8_t g_dash[5]= {0b000, 0b000, 0b111, 0b000, 0b000};
    static const uint8_t g_q[5]   = {0b110, 0b001, 0b010, 0b000, 0b010};
    static const uint8_t g_A[5]   = {0b010, 0b101, 0b111, 0b101, 0b101};
    static const uint8_t g_B[5]   = {0b110, 0b101, 0b110, 0b101, 0b110};
    static const uint8_t g_X[5]   = {0b101, 0b101, 0b010, 0b101, 0b101};
    static const uint8_t g_Y[5]   = {0b101, 0b101, 0b010, 0b010, 0b010};
    static const uint8_t g_L[5]   = {0b100, 0b100, 0b100, 0b100, 0b111};
    static const uint8_t g_Z[5]   = {0b111, 0b001, 0b010, 0b100, 0b111};
    static const uint8_t g_d[10][5] = {
        {0b111, 0b101, 0b101, 0b101, 0b111}, {0b010, 0b110, 0b010, 0b010, 0b111}, {0b111, 0b001, 0b111, 0b100, 0b111},
        {0b111, 0b001, 0b011, 0b001, 0b111}, {0b101, 0b101, 0b111, 0b001, 0b001}, {0b111, 0b100, 0b111, 0b001, 0b111},
        {0b111, 0b100, 0b111, 0b101, 0b111}, {0b111, 0b001, 0b010, 0b010, 0b010}, {0b111, 0b101, 0b111, 0b101, 0b111},
        {0b111, 0b101, 0b111, 0b001, 0b111},
    };
    static const uint8_t g_pct[5] = {0b101, 0b001, 0b010, 0b100, 0b101};
    static const uint8_t g_dot[5] = {0b000, 0b000, 0b000, 0b000, 0b010};
    static const uint8_t g_O[5]   = {0b111, 0b101, 0b101, 0b101, 0b111};
    static const uint8_t g_W[5]   = {0b101, 0b101, 0b111, 0b111, 0b101};
    static const uint8_t g_plus[5]= {0b000, 0b010, 0b111, 0b010, 0b000};
    if (c >= '0' && c <= '9')
        return g_d[c - '0'];
    switch (c)
    {
        case 'A': return g_A;
        case 'B': return g_B;
        case 'X': return g_X;
        case 'Y': return g_Y;
        case 'L': return g_L;
        case 'Z': return g_Z;
        case 'C': return g_C;
        case 'V': return g_V;
        case 'R': return g_R;
        case '-': return g_dash;
        case '%': return g_pct;
        case '+': return g_plus;
        case '.': return g_dot;
        case 'O': return g_O;
        case 'W': return g_W;
        default:  return g_q;
    }
}

static void fb_char_ink(int x, int y, char c, bool on)
{
    const uint8_t *g = glyph(c);
    for (int row = 0; row < 5; row++)
        for (int col = 0; col < 3; col++)
            if (g[row] & (1u << (2 - col)))
                fb_px(x + col, y + row, on);
}

static void fb_char(int x, int y, char c) { fb_char_ink(x, y, c, true); }

/* ---------- Bluetooth status icon ---------- */

static bool bt_valid = false;
static dw_bt_connection_state_t bt_last_state = DW_BT_STATE_IDLE;
static bool bt_last_lit = true;

// Bluetooth rune: (0,H/4) -> (W,3H/4) -> (W/2,H) -> (W/2,0) -> (W,H/4) -> (0,3H/4)
static void draw_bt_rune(int ox, int oy)
{
    const int mid = RUNE_W / 2;
    const int q1 = RUNE_H / 4;
    const int q3 = (RUNE_H * 3) / 4;
    fb_line(ox + 0,      oy + q1,       ox + RUNE_W, oy + q3);
    fb_line(ox + RUNE_W, oy + q3,       ox + mid,    oy + RUNE_H);
    fb_line(ox + mid,    oy + RUNE_H,   ox + mid,    oy + 0);
    fb_line(ox + mid,    oy + 0,        ox + RUNE_W, oy + q1);
    fb_line(ox + RUNE_W, oy + q1,       ox + 0,      oy + q3);
}

/* Bluetooth icon: solid when connected, blinking slowly when pairing and quickly when reconnecting, struck through when idle.
 * Like the other update_* functions it returns without drawing if nothing changed since the last time. */
static void update_bt_status(void)
{
    dw_bt_connection_state_t s = dw_bt_connection_state();
    uint32_t ms = to_ms_since_boot(get_absolute_time());
    bool lit = true;

    switch (s)
    {
        case DW_BT_STATE_PAIRING:
            lit = ((ms / BLINK_PAIRING_MS) & 1) == 0;
            break;
        case DW_BT_STATE_RECONNECTING:
            lit = ((ms / BLINK_RECONNECTING_MS) & 1) == 0;
            break;
        default:
            lit = true;
            break;
    }

    if (bt_valid && s == bt_last_state && lit == bt_last_lit)
        return;

    bt_valid = true;
    bt_last_state = s;
    bt_last_lit = lit;

    fb_fill_rect(STATUS_X0, BT_AREA_Y0, STATUS_X1 - STATUS_X0 + 1, BT_AREA_Y1 - BT_AREA_Y0 + 1, false);

    if (lit)
        draw_bt_rune(RUNE_X, RUNE_Y);

    // Disconnected: strike through the icon
    if (s == DW_BT_STATE_IDLE)
        fb_line(RUNE_X - 3, RUNE_Y + RUNE_H + 2, RUNE_X + RUNE_W + 1, RUNE_Y - 2);

    mark_dirty(STATUS_X0, STATUS_X1, BT_AREA_Y0, BT_AREA_Y1);
}

/* ---------- Maple bus status row ---------- */

// What each cell shows: 'C' controller, 'V' VMU, 'R' rumble pak, '-' nothing
static char maple_cells[3];
static bool maple_valid = false;

static char peripheral_letter(mp_peripheral_type_t t)
{
    switch (t)
    {
        case MP_PERIPHERAL_CONTROLLER:  return 'C';
        case MP_PERIPHERAL_VMU:         return 'V';
        case MP_PERIPHERAL_RUMBLE_PAK:  return 'R';
        default:                        return '-';
    }
}

__attribute__((unused)) static void update_maple_status(void)
{
    if (mpb == NULL)
        return;

    char now[3];
    // main peripheral: only trust it while the Maple loop is actually running
    now[0] = (mpb->state == MP_DREAMCAST_STATE_RUNNING)
                ? peripheral_letter(mpb->peripherals[0].type) : '-';
    now[1] = peripheral_letter(mpb->peripherals[1].type);
    now[2] = peripheral_letter(mpb->peripherals[2].type);

    if (maple_valid && memcmp(now, maple_cells, sizeof(now)) == 0)
        return;

    maple_valid = true;
    memcpy(maple_cells, now, sizeof(now));

    fb_fill_rect(STATUS_X0, MAPLE_Y0, STATUS_X1 - STATUS_X0 + 1, MAPLE_CELL_H, false);

    for (int i = 0; i < 3; i++)
    {
        int cx = MAPLE_X0 + i * MAPLE_CELL_STEP;
        if (now[i] != '-')
            fb_outline_rect(cx, MAPLE_Y0, MAPLE_CELL_W, MAPLE_CELL_H);
        fb_char(cx + 3, MAPLE_Y0 + 2, now[i]);      // 3x5 glyph centered in the 9x9 cell
    }

    mark_dirty(STATUS_X0, STATUS_X1, MAPLE_Y0, MAPLE_Y0 + MAPLE_CELL_H - 1);
}

/* ---------- Mini controller view ---------- */

typedef struct {
    uint16_t buttons;       // bit0 A, 1 B, 2 X, 3 Y, 4 up, 5 down, 6 left, 7 right, 8 start, 9 C, 10 Z
    uint8_t trig_l;         // 0..TRIG_INNER_W
    uint8_t trig_r;
    uint8_t stick_x;        // 0..STICK_TRAVEL
    uint8_t stick_y;
    uint8_t big_tl, big_tr;     // 0..BIG_TRIG_IN_W
    uint8_t big_sx, big_sy;     // 0..BIG_STICK_TRAVEL
} mini_state_t;

// ---- Large controller view (left 96 columns) ----
#define BIG_TRIG_Y          0
#define BIG_TRIG_H          7
#define BIG_TRIG_W          39
#define BIG_TRIG_IN_W       (BIG_TRIG_W - 2)
#define BIG_TRIG_L_X        6
#define BIG_TRIG_R_X        51
#define BIG_STICK_X         3
#define BIG_STICK_Y         11
#define BIG_STICK_SIZE      25
#define BIG_STICK_DOT       5
#define BIG_STICK_TRAVEL    (BIG_STICK_SIZE - 2 - BIG_STICK_DOT)    // 18
#define BIG_DPAD_X          4                                     // left cell's x; cells 7x7 on an 8 px pitch
#define BIG_DPAD_Y          39                                    // up cell's y
#define BIG_DPAD_CELL       7
#define BIG_FACE_CX         70                                    // top-left of the Y button
#define BIG_FACE_CY         15
#define BIG_FACE_SIZE       11
#define BIG_FACE_STEP       13
#define BIG_START_X         38
#define BIG_START_Y         52
#define BIG_START_W         20
#define BIG_START_H         7

#define RX_REFRESH_MS   50      // receiver view: redraw at most 20 times a second (blinking is 400 ms)

/* Which view is showing */
static dw_view_t view_mode = DW_VIEW_RECEIVER;     // start on the mirror of the receiver's screen

enum { B_A, B_B, B_X, B_Y, B_UP, B_DOWN, B_LEFT, B_RIGHT, B_START, B_C, B_Z };

static mini_state_t mini_last;
static bool mini_valid = false;
static uint32_t mini_last_ms = 0;

/* Collect everything that is drawn, already in screen units: a stick move too small to see is then not a change */
static void snapshot_controller(mini_state_t *m)
{
    // What to show: the controller state the receiver is sending the Dreamcast (streamed while this view is up), else
    // a Dreamcast pad wired to this unit (DW_MAPLE_HOST builds), else nothing pressed.
    controller_condition_t c = DEFAULT_CONTROLLER_CONDITION;
    dw_link_pad_t p;
    bool cz_c = false, cz_z = false;
    if (dw_link_pad(&p))
    {
        uint16_t b = (uint16_t)~p.buttons;   // active low -> 1 = pressed
        c.a = (b & DW_LINK_BTN_A) != 0; c.b = (b & DW_LINK_BTN_B) != 0;
        c.x = (b & DW_LINK_BTN_X) != 0; c.y = (b & DW_LINK_BTN_Y) != 0;
        c.start = (b & DW_LINK_BTN_START) != 0;
        c.d_up = (b & DW_LINK_BTN_UP) != 0; c.d_down = (b & DW_LINK_BTN_DOWN) != 0;
        c.d_left = (b & DW_LINK_BTN_LEFT) != 0; c.d_right = (b & DW_LINK_BTN_RIGHT) != 0;
        c.trigger_left = p.left_trigger; c.trigger_right = p.right_trigger;
        c.joy_x = p.joy_x; c.joy_y = p.joy_y;
        cz_c = (b & DW_LINK_BTN_C) != 0; cz_z = (b & DW_LINK_BTN_Z) != 0;
    }
#if DW_MAPLE_HOST
    else
        c = cond;                           // copy; core1 may update mid-copy, that's fine for display
#endif

    m->buttons = (uint16_t)((c.a ? 1u << B_A : 0) | (c.b ? 1u << B_B : 0) |
                            (c.x ? 1u << B_X : 0) | (c.y ? 1u << B_Y : 0) |
                            (c.d_up ? 1u << B_UP : 0) | (c.d_down ? 1u << B_DOWN : 0) |
                            (c.d_left ? 1u << B_LEFT : 0) | (c.d_right ? 1u << B_RIGHT : 0) |
                            (c.start ? 1u << B_START : 0) |
                            (cz_c ? 1u << B_C : 0) | (cz_z ? 1u << B_Z : 0));
    m->trig_l  = (uint8_t)((c.trigger_left  * TRIG_INNER_W) / 255);
    m->trig_r  = (uint8_t)((c.trigger_right * TRIG_INNER_W) / 255);
    m->stick_x = (uint8_t)((c.joy_x * STICK_TRAVEL) / 255);
    m->stick_y = (uint8_t)((c.joy_y * STICK_TRAVEL) / 255);
    m->big_tl  = (uint8_t)((c.trigger_left  * BIG_TRIG_IN_W) / 255);
    m->big_tr  = (uint8_t)((c.trigger_right * BIG_TRIG_IN_W) / 255);
    m->big_sx  = (uint8_t)((c.joy_x * BIG_STICK_TRAVEL) / 255);
    m->big_sy  = (uint8_t)((c.joy_y * BIG_STICK_TRAVEL) / 255);
}

// Box with its corner pixels knocked off, filled when pressed, optional letter (cut out when filled)
static void draw_key(int x, int y, int w, int h, bool pressed, char letter)
{
    if (pressed)
        fb_fill_rect(x, y, w, h, true);
    else
        fb_outline_rect(x, y, w, h);
    fb_px(x, y, false); fb_px(x + w - 1, y, false);
    fb_px(x, y + h - 1, false); fb_px(x + w - 1, y + h - 1, false);
    if (letter)
        fb_char_ink(x + (w - 3) / 2, y + (h - 5) / 2, letter, !pressed);
}

/* The large controller on the left: triggers, stick, d-pad, A B X Y and START */
static void draw_big(const mini_state_t *m)
{
    fb_fill_rect(VMU_X0, 0, VMU_X1 - VMU_X0 + 1, OLED_H, false);

    // Triggers: L fills from the left, R from the right, like the pad
    fb_char(1, BIG_TRIG_Y + 1, 'L');
    fb_outline_rect(BIG_TRIG_L_X, BIG_TRIG_Y, BIG_TRIG_W, BIG_TRIG_H);
    fb_fill_rect(BIG_TRIG_L_X + 1, BIG_TRIG_Y + 1, m->big_tl, BIG_TRIG_H - 2, true);
    fb_outline_rect(BIG_TRIG_R_X, BIG_TRIG_Y, BIG_TRIG_W, BIG_TRIG_H);
    fb_fill_rect(BIG_TRIG_R_X + 1 + (BIG_TRIG_IN_W - m->big_tr), BIG_TRIG_Y + 1, m->big_tr, BIG_TRIG_H - 2, true);
    fb_char(BIG_TRIG_R_X + BIG_TRIG_W + 2, BIG_TRIG_Y + 1, 'R');

    // Stick: box, centre tick, dot
    fb_outline_rect(BIG_STICK_X, BIG_STICK_Y, BIG_STICK_SIZE, BIG_STICK_SIZE);
    fb_px(BIG_STICK_X + BIG_STICK_SIZE / 2, BIG_STICK_Y + BIG_STICK_SIZE / 2, true);
    fb_fill_rect(BIG_STICK_X + 1 + m->big_sx, BIG_STICK_Y + 1 + m->big_sy, BIG_STICK_DOT, BIG_STICK_DOT, true);

    // D-pad
    const int p = BIG_DPAD_CELL + 1;
    draw_key(BIG_DPAD_X + p,     BIG_DPAD_Y,         BIG_DPAD_CELL, BIG_DPAD_CELL, m->buttons & (1u << B_UP), 0);
    draw_key(BIG_DPAD_X,         BIG_DPAD_Y + p,     BIG_DPAD_CELL, BIG_DPAD_CELL, m->buttons & (1u << B_LEFT), 0);
    draw_key(BIG_DPAD_X + 2 * p, BIG_DPAD_Y + p,     BIG_DPAD_CELL, BIG_DPAD_CELL, m->buttons & (1u << B_RIGHT), 0);
    draw_key(BIG_DPAD_X + p,     BIG_DPAD_Y + 2 * p, BIG_DPAD_CELL, BIG_DPAD_CELL, m->buttons & (1u << B_DOWN), 0);

    // Face buttons, Dreamcast layout: Y top, X left, B right, A bottom
    const int q = BIG_FACE_STEP, f = BIG_FACE_SIZE;
    draw_key(BIG_FACE_CX,     BIG_FACE_CY,         f, f, m->buttons & (1u << B_Y), 'Y');
    draw_key(BIG_FACE_CX - q, BIG_FACE_CY + q,     f, f, m->buttons & (1u << B_X), 'X');
    draw_key(BIG_FACE_CX + q, BIG_FACE_CY + q,     f, f, m->buttons & (1u << B_B), 'B');
    draw_key(BIG_FACE_CX,     BIG_FACE_CY + 2 * q, f, f, m->buttons & (1u << B_A), 'A');

    // START
    draw_key(BIG_START_X, BIG_START_Y, BIG_START_W, BIG_START_H, m->buttons & (1u << B_START), 0);

    mark_dirty(VMU_X0, VMU_X1, 0, OLED_H - 1);
}

/* The C and Z buttons, in the strip on the right */
static void draw_controller(const mini_state_t *m)
{
    fb_fill_rect(STATUS_X0, CTRL_AREA_Y0, STATUS_X1 - STATUS_X0 + 1, CTRL_AREA_Y1 - CTRL_AREA_Y0 + 1, false);

    // The rest of the strip stays empty: the large view on the left shows the triggers, stick, d-pad, A/B/X/Y and START
    // (a smaller copy of them used to sit here, from before the large view existed).

#if !DW_MAPLE_HOST
    // No Dreamcast pad port on this unit: the row under the Bluetooth icon shows the C and Z buttons instead
    fb_fill_rect(STATUS_X0, MAPLE_Y0, STATUS_X1 - STATUS_X0 + 1, MAPLE_CELL_H, false);
    draw_key(MAPLE_X0 + 2, MAPLE_Y0, MAPLE_CELL_W + 2, MAPLE_CELL_H, m->buttons & (1u << B_C), 'C');
    draw_key(MAPLE_X0 + 2 + MAPLE_CELL_W + 4, MAPLE_Y0, MAPLE_CELL_W + 2, MAPLE_CELL_H, m->buttons & (1u << B_Z), 'Z');
    mark_dirty(STATUS_X0, STATUS_X1, MAPLE_Y0, CTRL_AREA_Y1);
#else
    mark_dirty(STATUS_X0, STATUS_X1, CTRL_AREA_Y0, CTRL_AREA_Y1);
#endif
}

/* Redraws the controller if anything moved, at most every CTRL_REFRESH_MS */
static void update_controller(void)
{
    uint32_t ms = to_ms_since_boot(get_absolute_time());
    if (mini_valid && (ms - mini_last_ms) < CTRL_REFRESH_MS)
        return;

    mini_state_t m;
    snapshot_controller(&m);

    if (mini_valid && memcmp(&m, &mini_last, sizeof(m)) == 0)
        return;

    mini_valid = true;
    mini_last = m;
    mini_last_ms = ms;
    draw_controller(&m);
    draw_big(&m);
}

/* ---------- battery ---------- */

/* Low, and not charging: worth a warning */
static bool battery_low(const dw_battery_t *b)
{
    return b->present && b->pct_known && !b->charging && b->pct < DW_BATTERY_LOW_PCT;
}

static bool bat_valid = false;
static dw_battery_t bat_last;

static void update_battery(void)
{
    dw_battery_t b = dw_battery_get();
    if (bat_valid && b.present == bat_last.present && b.pct_known == bat_last.pct_known && b.pct == bat_last.pct &&
        b.charging == bat_last.charging)
        return;
    bat_valid = true;
    bat_last = b;

    fb_fill_rect(STATUS_X0, BAT_Y0, STATUS_X1 - STATUS_X0 + 1, BAT_Y1 - BAT_Y0 + 1, false);
    if (b.present)                              // no fuel gauge: the area stays empty, as before
    {
        fb_outline_rect(BAT_X, BAT_BODY_Y, BAT_BODY_W, BAT_BODY_H);
        fb_fill_rect(BAT_X + BAT_BODY_W, BAT_BODY_Y + 2, 2, BAT_BODY_H - 4, true);
        int inner = BAT_BODY_W - 4;             // 1 px gap inside the outline
        int fill = b.pct_known ? (b.pct * inner + 50) / 100 : 0;
        if (fill < 1 && b.pct_known && b.pct > 0)
            fill = 1;
        fb_fill_rect(BAT_X + 2, BAT_BODY_Y + 2, fill, BAT_BODY_H - 4, true);

        char t[6];
        int n = b.pct_known ? snprintf(t, sizeof(t), "%s%u%%", b.charging ? "+" : "", b.pct)
                            : snprintf(t, sizeof(t), "%s--%%", b.charging ? "+" : "");
        int w = n * 4 - 1;
        int x = STATUS_X0 + ((STATUS_X1 - STATUS_X0 + 1) - w) / 2;
        bool low = battery_low(&b);
        int y = low ? BAT_TEXT_Y - 2 : BAT_TEXT_Y;      // up a little, to make room for LOW
        for (int i = 0; i < n; i++)
            fb_char(x + i * 4, y, t[i]);
        if (low)
            for (int i = 0; i < 3; i++)
                fb_char(STATUS_X0 + 11 + i * 4, y + 7, "LOW"[i]);
    }
    mark_dirty(STATUS_X0, STATUS_X1, BAT_Y0, BAT_Y1);
}

/* ---------- receiver view ----------
 * Drawn whole into a second buffer with the receiver's own code, compared with what is showing, and only the area that differs
 * is sent. */

static uint8_t rx_fb[OLED_PAGES * OLED_W];
static uint32_t rx_last_ms = 0;
static bool rx_valid = false;

// The view the receiver's screen would show. With no link, crosses for its controller and SD card and no bank number.
static void build_rx_view(rx_screen_view_t *v, uint32_t ms)
{
    dw_link_status_t st;
    memset(v, 0, sizeof(*v));
    v->vmu = dw_link_vmu();
    v->blink_on = ((ms / RX_SCREEN_BLINK_MS) & 1u) == 0;
    if (dw_link_status(&st, NULL))
    {
        v->pad = (rx_pad_t)st.pad;
        v->sd = (rx_sd_t)st.sd;
        v->bank = st.bank;
        v->switching = st.switching;
        v->next_bank = st.next_bank;
        v->banks_known = st.banks_known;
        v->banks_used = st.banks_used;
        v->notice = st.notice;
    }
    else
    {
        v->pad = RX_PAD_NONE;
        v->sd = RX_SD_NONE;
        v->bank = 0xFF;                     // not drawn
    }
}

/* A small upright battery, nearly empty, in the free space left of the bank number. Drawn into rx_fb. */
static void draw_low_mark(void)
{
    static const uint8_t col[6] = { 0xFC, 0x84, 0xA7, 0xA7, 0x84, 0xFC };  // one byte = 8 pixels down, lowest bit on top
    memcpy(&rx_fb[6 * OLED_W + 99], col, sizeof(col));                     // x 99..104, y 48..55
}

static void update_receiver_view(void)
{
    uint32_t ms = to_ms_since_boot(get_absolute_time());
    if (rx_valid && (ms - rx_last_ms) < RX_REFRESH_MS)
        return;
    rx_last_ms = ms;

    rx_screen_view_t v;
    build_rx_view(&v, ms);
    rx_screen_render(&v, rx_fb);
    dw_battery_t b = dw_battery_get();
    if (battery_low(&b) && v.blink_on)
        draw_low_mark();
    rx_valid = true;

    // mark only the changed area (bounding box of differing bytes)
    int x0 = OLED_W, x1 = -1, p0 = OLED_PAGES, p1 = -1;
    for (int p = 0; p < OLED_PAGES; p++)
        for (int x = 0; x < OLED_W; x++)
            if (fb[p * OLED_W + x] != rx_fb[p * OLED_W + x])
            {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (p < p0) p0 = p;
                if (p > p1) p1 = p;
            }
    if (x1 < 0)
        return;
    memcpy(fb, rx_fb, sizeof(fb));
    mark_dirty(x0, x1, p0 * 8, p1 * 8 + 7);
}

/* ---------- start-up picture ---------- */

/* The logo at the top and the version under it, both at 2x. The logo is stored upside down, as a VMU wants it. */
static void draw_splash(void)
{
    const uint8_t *logo = vmu_static_dw_logo + 8;
    for (int y = 0; y < 24; y++)                        // without its bottom rows, the words: too small to read here
        for (int x = 0; x < VMU_W; x++)
        {
            int sx = VMU_W - 1 - x, sy = VMU_H - 1 - y;
            if ((logo[sy * VMU_STRIDE + (sx >> 3)] >> (7 - (sx & 7))) & 1)
                fb_fill_rect(16 + x * 2, y * 2, 2, 2, true);
        }
    const char *t = DW_FW_VERSION;
    int n = (int)strlen(t), x0 = (OLED_W - (n * 8 - 2)) / 2;
    for (int i = 0; i < n; i++)
    {
        const uint8_t *g = glyph(t[i]);
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 3; c++)
                if (g[r] & (1u << (2 - c)))
                    fb_fill_rect(x0 + i * 8 + c * 2, 53 + r * 2, 2, 2, true);
    }
    mark_dirty(0, OLED_W - 1, 0, OLED_H - 1);
}

/* Start whichever view is chosen on an empty screen: everything is drawn again */
static void restart_view(void)
{
    memset(fb, 0, sizeof(fb));
    bt_valid = maple_valid = mini_valid = rx_valid = bat_valid = false;
    mark_dirty(0, OLED_W - 1, 0, OLED_H - 1);
}

/* If the panel was cut off in the middle of a byte it can still be holding SDA low, which blocks the bus. Up to nine clock
 * pulses let it finish. The pins are only ever pulled low or let go, never driven high. */
static void bus_unblock(void)
{
    gpio_init(DW_DISPLAY_SDA_PIN);
    gpio_init(DW_DISPLAY_SCL_PIN);
    gpio_pull_up(DW_DISPLAY_SDA_PIN);
    gpio_pull_up(DW_DISPLAY_SCL_PIN);
    busy_wait_us(10);
    for (int i = 0; i < 9 && !gpio_get(DW_DISPLAY_SDA_PIN); i++)
    {
        gpio_put(DW_DISPLAY_SCL_PIN, 0);
        gpio_set_dir(DW_DISPLAY_SCL_PIN, GPIO_OUT);
        busy_wait_us(5);
        gpio_set_dir(DW_DISPLAY_SCL_PIN, GPIO_IN);
        busy_wait_us(5);
    }
}

/* ---------- public API ---------- */

/* Set the panel up and start with an empty picture. Also used to bring back one that stopped answering. */
static bool panel_init(void)
{
    retry_ms = to_ms_since_boot(get_absolute_time());
    bus_unblock();
    i2c_init(DW_DISPLAY_I2C, DW_DISPLAY_I2C_HZ);
    gpio_set_function(DW_DISPLAY_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(DW_DISPLAY_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(DW_DISPLAY_SDA_PIN);   // module normally has its own pull-ups; harmless extra
    gpio_pull_up(DW_DISPLAY_SCL_PIN);

    static const uint8_t init_seq[][2] = {
        {0xAE, 0xFF},       // display off
        {0xD5, 0x80},       // clock divide / oscillator
        {0xA8, 0x3F},       // multiplex ratio: 64 rows
        {0xD3, 0x00},       // display offset 0
        {0x40, 0xFF},       // start line 0
        {0x8D, 0x14},       // enable charge pump
        {0x20, 0x02},       // PAGE addressing mode (we set page/column explicitly)
        {0xA1, 0xFF},       // segment remap (flip horizontally)
        {0xC8, 0xFF},       // COM scan direction reversed (flip vertically)
        {0xDA, 0x12},       // COM pins config for 128x64
        {0x81, 0xCF},       // contrast
        {0xD9, 0xF1},       // pre-charge
        {0xDB, 0x40},       // VCOMH deselect
        {0xA4, 0xFF},       // follow RAM contents
        {0xA6, 0xFF},       // normal (non-inverted)
    };

    for (size_t i = 0; i < sizeof(init_seq) / sizeof(init_seq[0]); i++)
    {
        // 0xFF in the second byte means "no argument"
        size_t n = init_seq[i][1] == 0xFF ? 1 : 2;
        if (!oled_cmd(init_seq[i], n))
        {
            DEBUG_PRINT("No SSD1306 found at 0x%02X\r\n", DW_DISPLAY_ADDR);
            present = false;
            return false;
        }
    }

    const uint8_t on = 0xAF;
    oled_cmd(&on, 1);

    present = true;
    memset(fb, 0, sizeof(fb));
    dirty = false;
    restart_view();                             // sends everything, which also clears power-on garbage
    return true;
}

bool dw_display_init(void)
{
    bool ok = panel_init();
    splash = ok;
    splash_ms = to_ms_since_boot(get_absolute_time());
    if (ok)
        draw_splash();
    return ok;
}

void dw_display_set_view(dw_view_t v)
{
    if (v == view_mode)
        return;
    view_mode = v;
    if (!present)
        return;
    splash = false;
    restart_view();
}

dw_view_t dw_display_view(void) { return view_mode; }

void dw_display_task(void)
{
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (!present)
    {
        if ((uint32_t)(now - retry_ms) >= OLED_RETRY_MS)
            panel_init();
        return;
    }

    if (splash && (uint32_t)(now - splash_ms) >= DW_SPLASH_MS)
    {
        splash = false;
        restart_view();
    }

    if (splash)
        ;                                       // drawn already: only the sending below is left
    else if (view_mode == DW_VIEW_RECEIVER)
        update_receiver_view();
    else
    {
        update_bt_status();
#if DW_MAPLE_HOST
        update_maple_status();
#endif
        update_controller();
        update_battery();
    }

    if (!dirty)
        return;

    /* One page per call: the rest waits for the next pass of the main loop */
    // Set page and start column, then send one page of the dirty column range
    int col = dirty_x0 + COLUMN_OFFSET;
    uint8_t pos[3] = {
        (uint8_t)(0xB0 | next_page),                // page address
        (uint8_t)(0x00 | (col & 0x0F)),             // column low nibble
        (uint8_t)(0x10 | ((col >> 4) & 0x0F)),      // column high nibble
    };

    if (!oled_cmd(pos, 3) ||
        !oled_data(&fb[next_page * OLED_W + dirty_x0], (size_t)(dirty_x1 - dirty_x0 + 1)))
    {
        // Display went away: leave it alone, and set it up again in OLED_RETRY_MS
        retry_ms = now;
        DEBUG_PRINT("SSD1306 write failed\r\n");
        present = false;
        dirty = false;
        return;
    }

    if (next_page >= dirty_p1)
        dirty = false;
    else
        next_page++;
}
