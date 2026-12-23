/* Host test for the Dreamwave controller's screen side:
 *   - the SSD1306 screen (controller view, receiver view) against a model of the panel
 *   - the screen button (short = switch view, long = next bank)
 *   - end to end with the RECEIVER's real link code (rx_link.c): what the receiver sends is fed into the controller,
 *     and the controller's receiver view must match, pixel for pixel, what the receiver draws on its own screen
 *   - the ST7789 screen's game / SD card fields filled from the link
 * Both sides' Bluetooth calls go to one fake BTstack (the receiver's tests/fake_btstack.c). */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include "maple.h"
#include "dw_bt_hid.h"
#include "dw_screen.h"
#include "dw_button.h"
#include "dw_link.h"
#include "display/ssd1306/dw_display.h"
#include "display/st7789/dw_tft.h"
#include "link/rx_link.h"
#include "fake_btstack.h"
#include "controller.h"
#include "dw_battery.h"
#include "dw_power.h"
#include "dw_config.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---------------------------------------------------------------- fakes: Pico, controller firmware */
i2c_inst_t *i2c0 = (i2c_inst_t *)1;
static uint64_t now_us = 5000000;
absolute_time_t get_absolute_time(void) { return now_us; }
void gpio_set_function(unsigned p, int f) { (void)p; (void)f; }
static bool pin_pulled_up[32];
void gpio_pull_up(unsigned p) { pin_pulled_up[p & 31] = true; }
void gpio_pull_down(unsigned p) { pin_pulled_up[p & 31] = false; }
void busy_wait_us(uint64_t us) { (void)us; }
static int bus_pullups = 1;     /* the gauge board's pull-ups: 1 powered, 0 missing (float), -1 to an unpowered VIN */
void gpio_init(unsigned p) { (void)p; }
void gpio_set_dir(unsigned p, bool o) { (void)p; (void)o; }
static bool button_down = false, next_down = false, prev_down = false;
bool gpio_get(unsigned p)                                       /* pulled up: pressed reads low */
{
    if (p == DW_BUTTON_PIN) return !button_down;
    if (p == DW_BUTTON_BANK_NEXT_PIN) return !next_down;
    if (p == DW_BUTTON_BANK_PREV_PIN) return !prev_down;
    if (p == DW_BATTERY_SDA_PIN || p == DW_BATTERY_SCL_PIN)
        return bus_pullups > 0 ? true : bus_pullups < 0 ? false : pin_pulled_up[p];
    return true;
}
unsigned i2c_init(i2c_inst_t *i, unsigned hz) { (void)i; return hz; }
static dw_bt_connection_state_t bt = DW_BT_STATE_CONNECTED;
dw_bt_connection_state_t dw_bt_connection_state() { return bt; }
mp_dreamcast_t *mpb; controller_condition_t cond = DEFAULT_CONTROLLER_CONDITION;

/* receiver side: the two calls rx_link.c makes into its VMU code */
static uint8_t rx_bank = 0; static int rx_bank_sets = 0;
uint8_t vmu_get_bank(void) { return rx_bank; }
uint8_t vmu_port_step_base(void) { return rx_bank; }
void vmu_set_bank(uint8_t b) { rx_bank = b; rx_bank_sets++; }
/* ...and the controller state it reads (what it is sending the Dreamcast) */
static dc_controller_state_t g_cs = DC_STATE_NEUTRAL;
void controller_state_read(dc_controller_state_t *dst) { *dst = g_cs; }

/* SSD1306 model, page addressing */
static uint8_t gram[8][128]; static int pg, col; static bool panel_present = true;
static bool panel_on = false; static int panel_tries;
void gpio_put(unsigned p, bool on) { (void)p; (void)on; }
static int oled_write(uint8_t addr, const uint8_t *src, size_t len)
{
    panel_tries++;
    if (!panel_present || addr != 0x3C) return -2;
    if (src[0] == 0x00) {
        for (size_t k = 1; k < len; k++) {
            uint8_t c = src[k];
            if (len == 2 && c == 0xAF) panel_on = true;
            if ((c & 0xF0) == 0xB0) pg = c & 7;
            else if ((c & 0xF0) == 0x00 && len == 4) col = (col & 0xF0) | (c & 0x0F);
            else if ((c & 0xF0) == 0x10 && len == 4) col = (col & 0x0F) | ((c & 0x0F) << 4);
        }
    } else if (src[0] == 0x40) {
        for (size_t k = 1; k < len; k++) { if (col < 128) gram[pg][col] = src[k]; col++; }
    }
    return (int)len;
}

/* MAX17048 model on I2C1: registers as 16-bit big-endian words */
i2c_inst_t *i2c1 = (i2c_inst_t *)2;
static bool gauge_present = false;
static uint16_t gauge_reg[0x20] = { [0x08] = 0x0012 };
static uint8_t gauge_ptr;
int i2c_write_timeout_us(i2c_inst_t *i, uint8_t addr, const uint8_t *src, size_t len, bool nostop, unsigned t)
{
    (void)nostop; (void)t;
    if (i == i2c0) return oled_write(addr, src, len);
    if (i != i2c1 || addr != DW_BATTERY_I2C_ADDR || !gauge_present || bus_pullups <= 0) return -2;
    gauge_ptr = src[0];
    return (int)len;
}
int i2c_read_timeout_us(i2c_inst_t *i, uint8_t addr, uint8_t *dst, size_t len, bool nostop, unsigned t)
{
    (void)nostop; (void)t;
    if (i != i2c1 || addr != DW_BATTERY_I2C_ADDR || !gauge_present || bus_pullups <= 0) return -2;
    if (len == 1) { dst[0] = 0; return 1; }                 /* the address scan */
    if (len != 2) return -2;
    uint16_t v = gauge_ptr < 0x20 ? gauge_reg[gauge_ptr] : 0;
    dst[0] = (uint8_t)(v >> 8); dst[1] = (uint8_t)v;
    return 2;
}
/* VSYS / VBUS (dw_power.h): off unless a test turns it on, so the gauge tests see a board without them */
static bool power_ok = false, fake_vbus = false; static uint16_t fake_vsys = 3800; static int power_reads;
void dw_power_init(void) {}
bool dw_power_read(uint16_t *mv, bool *vbus) { if (!power_ok) return false; power_reads++; *mv = fake_vsys; *vbus = fake_vbus; return true; }
static int px(int x, int y) { return (gram[y >> 3][x] >> (y & 7)) & 1; }
static int count_lit(int x0, int x1, int y0, int y1)
{ int n = 0; for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) n += px(x, y); return n; }
static bool gram_equals(const uint8_t fb[RX_SCREEN_BYTES]) { return memcmp(gram, fb, RX_SCREEN_BYTES) == 0; }

static uint32_t ms(void) { return (uint32_t)(now_us / 1000); }
static void run(int n) { for (int t = 0; t < n; t++) { now_us += 1000; dw_battery_task(); dw_screen_task(); } }  /* as main.c's loop */

static void shot(const char *name)
{
    FILE *f = fopen(name, "wb"); fprintf(f, "P5 %d %d 255\n", 128 * 4, 64 * 4);
    for (int y = 0; y < 256; y++) for (int x = 0; x < 512; x++) fputc(px(x / 4, y / 4) ? 0xE8 : 0x10, f);
    fclose(f);
}

/* ---------------------------------------------------------------- the radio between the two */
#define RX_CID 0x40             /* the receiver's channel id in the fake */
#define DW_CID 0x77             /* the controller's */
static int delivered;           /* receiver sends already handed to the controller */
static int controller_sends;    /* where the controller's sends start in the fake's log */

/* hand everything the receiver sent to the controller, as dw_bt_hid.c's L2CAP handler does */
static void deliver(void)
{
    fake_bt_pump();
    for (; delivered < fake_bt.n_sent; delivered++)
    {
        if (fake_bt.sent_cid[delivered] != RX_CID)
            continue;
        if (fake_bt.sent_len[delivered] == DW_LINK_VMU_BYTES)
        {
            dw_screen_vmu(fake_bt.sent[delivered]);
            dw_link_on_vmu(fake_bt.sent[delivered]);
        }
        else
            dw_link_on_data(fake_bt.sent[delivered], fake_bt.sent_len[delivered]);
    }
}

/* the controller asked to send: let it, and hand what it sent to the receiver */
static void controller_radio(void)
{
  for (int round = 0; round < 8; round++)
  {
    if (!fake_bt.can_send_waiting || fake_bt.can_send_cid != DW_CID)
        return;
    fake_bt.can_send_waiting = 0;
    int from = fake_bt.n_sent;
    dw_link_on_can_send();
    for (int i = from; i < fake_bt.n_sent; i++)
        if (fake_bt.sent_cid[i] == DW_CID)
        {
            fake_bt_data(fake_bt.sent[i], fake_bt.sent_len[i]);
            controller_sends++;
        }
    delivered = fake_bt.n_sent;
  }
}

static rx_screen_view_t rx_view(const uint8_t *vmu, rx_pad_t pad, rx_sd_t sd, uint8_t bank)
{
    rx_screen_view_t v; memset(&v, 0, sizeof(v));
    v.vmu = vmu; v.pad = pad; v.sd = sd; v.bank = bank; v.blink_on = true;
    return v;
}
static vmu_store_status_t rx_store(uint8_t bank)
{
    vmu_store_status_t s; memset(&s, 0, sizeof(s));
    s.bank = bank; s.sd_available = true;
    return s;
}

/* ---------------------------------------------------------------- tests */

static void test_rotation(void)
{
    uint8_t a[192], b[192], c[192];
    for (int k = 0; k < 192; k++) a[k] = (uint8_t)rand();
    dw_screen_rotate180(a, b); dw_screen_rotate180(b, c);
    CHECK(memcmp(a, c, 192) == 0);
    memset(a, 0, 192); a[0] = 0x80;
    dw_screen_rotate180(a, b);
    CHECK(b[191] == 0x01);
}

static void test_button(void)
{
    dw_button_t b; memset(&b, 0, sizeof(b));
    uint32_t t = 1000;
    int shorts = 0, longs = 0, downs = 0;
#define FEED(p, n) for (int _i = 0; _i < (n); _i++, t++) { dw_button_event_t e = dw_button_update(&b, (p), t); shorts += e == DW_BUTTON_SHORT; longs += e == DW_BUTTON_LONG; downs += e == DW_BUTTON_DOWN; }
    FEED(true, 100); FEED(false, 100);
    CHECK(shorts == 1 && longs == 0 && downs == 1);
    /* bounce: 10 ms blips are ignored */
    FEED(true, 10); FEED(false, 10); FEED(true, 10); FEED(false, 100);
    CHECK(shorts == 1 && downs == 1);
    /* long: fires once while held, no short on release */
    FEED(true, 2000); FEED(false, 100);
    CHECK(longs == 1 && shorts == 1);
    /* just under long: short */
    FEED(true, DW_BUTTON_LONG_MS - DW_BUTTON_DEBOUNCE_MS - 5); FEED(false, 100);
    CHECK(shorts == 2 && longs == 1);
    /* a contact that bounces while held does not end the press */
    FEED(true, 300); FEED(false, 5); FEED(true, 600); FEED(false, 100);
    CHECK(longs == 2 && shorts == 2 && downs == 4);         /* one DOWN per real press */
    /* time wrapping */
    t = 0xFFFFFF00u;
    FEED(true, 100); FEED(false, 100);
    CHECK(shorts == 3);
#undef FEED
}

static void press(int held_ms) { button_down = true; run(held_ms); button_down = false; run(60); }

static void test_end_to_end(void)
{
    fake_bt_reset();
    fake_bt.next_cid = RX_CID;
    mpb = calloc(1, sizeof(*mpb));
    mpb->state = MP_DREAMCAST_STATE_RUNNING;
    mpb->peripherals[0].type = MP_PERIPHERAL_CONTROLLER;

    /* starts on the receiver view, with no link yet: crosses for its pad and card, no bank number */
    dw_screen_init();
    run(300);
    /* first the logo and the version, then the view */
    shot("shots/0_splash.pgm");
    CHECK(count_lit(0, 127, 0, 47) > 300 && count_lit(0, 127, 53, 62) > 150);
    run(3000);
    CHECK(count_lit(0, 95, 0, 63) == 0);
    CHECK(dw_display_view() == DW_VIEW_RECEIVER);
    shot("shots/2_receiver_view_no_link.pgm");
    {
        uint8_t want[RX_SCREEN_BYTES];
        rx_screen_view_t v = rx_view(NULL, RX_PAD_NONE, RX_SD_NONE, 0xFF);
        rx_screen_render(&v, want);
        CHECK(gram_equals(want));
    }

    /* short press: the controller view; another: back */
    press(100);
    CHECK(dw_display_view() == DW_VIEW_CONTROLLER);
    run(200);
    shot("shots/1_controller_view.pgm");
    int ctl_lit = count_lit(0, 95, 0, 63);
    CHECK(ctl_lit > 200);                                       /* the big controller picture */
    press(100);
    CHECK(dw_display_view() == DW_VIEW_RECEIVER);
    run(200);

    /* the receiver finds the Dreamwave and opens the channel; the controller accepts it */
    static const uint8_t addr[6] = { 0xDC, 1, 2, 3, 4, 5 };
    rx_link_device_ready((void *)1, addr, "Dreamwave Controller");
    fake_bt_open(ERROR_CODE_SUCCESS);
    dw_link_on_open(DW_CID);
    CHECK(rx_link_is_open() && dw_link_connected());

    /* the console has drawn something: a frame round the edge and a diagonal */
    uint8_t lcd[192]; memset(lcd, 0, sizeof(lcd));
    for (int x = 0; x < 48; x++) { lcd[x / 8] |= (uint8_t)(0x80 >> (x % 8)); lcd[31 * 6 + x / 8] |= (uint8_t)(0x80 >> (x % 8)); }
    for (int y = 0; y < 32; y++) { lcd[y * 6] |= 0x80; lcd[y * 6 + 5] |= 0x01; lcd[y * 6 + (y + 8) / 8] |= (uint8_t)(0x80 >> ((y + 8) % 8)); }

    rx_screen_view_t rv = rx_view(lcd, RX_PAD_READY, RX_SD_OK, 3);
    vmu_store_status_t st = rx_store(3);
    rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
    deliver();
    run(200);
    shot("shots/3_receiver_view_mirror.pgm");
    {
        uint8_t want[RX_SCREEN_BYTES];
        rx_screen_render(&rv, want);                            /* what the receiver itself has on its screen */
        CHECK(gram_equals(want));
    }

    /* the receiver's card is writing and a bank switch is under way: still the same picture, blink for blink */
    rv.sd = RX_SD_WRITING; rv.switching = true; rv.next_bank = 4;
    st.switching = true; st.next_bank = 4;
    rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
    deliver();
    for (int k = 0; k < 6; k++)
    {
        run(150);
        uint8_t want[RX_SCREEN_BYTES];
        rx_screen_view_t v = rv;
        v.blink_on = ((ms() / RX_SCREEN_BLINK_MS) & 1u) == 0;
        uint32_t mod = ms() % RX_SCREEN_BLINK_MS;
        if (mod < 60 || mod > RX_SCREEN_BLINK_MS - 10)
            continue;                                           /* right at a blink edge the panel may be a frame behind */
        rx_screen_render(&v, want);
        CHECK(gram_equals(want));
    }

    /* bank buttons: one step per press, at once; holding does not repeat */
    rx_bank = 3; rx_bank_sets = 0;
    next_down = true; run(50);
    controller_radio();
    CHECK(rx_bank_sets == 1 && rx_bank == 4);
    run(1500);
    controller_radio();
    next_down = false; run(60);
    CHECK(rx_bank_sets == 1);
    prev_down = true; run(50); prev_down = false; run(60);
    prev_down = true; run(50); prev_down = false; run(60);
    controller_radio();
    CHECK(rx_bank_sets == 3 && rx_bank == 2);
    rx_bank = 0; prev_down = true; run(50); prev_down = false; run(60);   /* 0 wraps to 9 */
    controller_radio();
    CHECK(rx_bank == 9);
    /* the screen button: a long hold does nothing (no bank step, no view switch) */
    rx_bank_sets = 0;
    button_down = true; run(DW_BUTTON_LONG_MS + 300); button_down = false; run(60);
    controller_radio();
    CHECK(rx_bank_sets == 0);
    CHECK(dw_display_view() == DW_VIEW_RECEIVER);

    /* the controller view shows what the receiver is sending the Dreamcast: here A and Z held, stick right, L full */
    press(100);
    CHECK(dw_display_view() == DW_VIEW_CONTROLLER);
    controller_radio();                                         /* "stream on" reaches the receiver */
    g_cs.buttons = (uint16_t)(DC_BUTTONS_RELEASED & ~(DC_BTN_A | DC_BTN_Z));
    g_cs.joy_x = 255; g_cs.left_trigger = 255;
    rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
    deliver();
    run(200);
    shot("shots/4_controller_view_ps5.pgm");
    /* for the README: a few inputs held, and this unit's battery shown (VSYS) */
    power_ok = true; fake_vbus = false; fake_vsys = 3900; dw_battery_init();
    g_cs.buttons = (uint16_t)(DC_BUTTONS_RELEASED & ~(DC_BTN_A | DC_BTN_DPAD_RIGHT));
    g_cs.joy_x = 200; g_cs.joy_y = 60; g_cs.left_trigger = 0; g_cs.right_trigger = 170;
    rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
    deliver();
    run(300);
    shot("shots/9_controller_view_readme.pgm");
    /* the colour screen's controller view gets the same state */
    {
        static dw_tft_t ct;
        memset(&ct, 0, sizeof(ct));
        dw_tft_collect_local(&ct);
        const ui_pad_t *pd = &dw_tft_state(&ct)->pad;
        CHECK(pd->valid && pd->held == (UI_PAD_A | UI_PAD_RIGHT));
        CHECK(pd->jx == 200 && pd->jy == 60 && pd->lt == 0 && pd->rt == 170 && pd->j2x == 128);
        dw_link_set_pad_stream(false);                          /* the view closed: no state any more */
        dw_tft_collect_local(&ct);
        CHECK(!dw_tft_state(&ct)->pad.valid);
        dw_link_set_pad_stream(true);
        controller_radio();
    }
    power_ok = false; dw_battery_init();
    g_cs.buttons = (uint16_t)(DC_BUTTONS_RELEASED & ~(DC_BTN_A | DC_BTN_Z));
    g_cs.joy_x = 255; g_cs.joy_y = 128; g_cs.left_trigger = 255; g_cs.right_trigger = 0;
    rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
    deliver();
    run(200);
    CHECK(count_lit(71, 79, 42, 50) > 60);                      /* A filled */
    CHECK(count_lit(71, 79, 16, 24) < 30);                      /* Y not */
    CHECK(count_lit(7, 43, 1, 5) == 37 * 5);                    /* L trigger full */
    CHECK(count_lit(4 + 18, 4 + 18 + 4, 12 + 9, 12 + 9 + 4) == 25);   /* stick dot hard right, centred vertically */
    CHECK(count_lit(113, 121, 24, 30) > 40);                    /* Z key (strip) filled */
    CHECK(count_lit(100, 108, 24, 30) < 25);                    /* C key not */

    /* it follows the pad: released */
    g_cs = (dc_controller_state_t)DC_STATE_NEUTRAL;
    run(40);
    rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
    deliver();
    run(200);
    CHECK(count_lit(71, 79, 42, 50) < 30);
    CHECK(count_lit(4 + 9, 4 + 9 + 4, 12 + 9, 12 + 9 + 4) == 25);     /* stick dot centred */

    /* back to the mirror: the stream stops */
    press(100);
    CHECK(dw_display_view() == DW_VIEW_RECEIVER);
    controller_radio();
    int before_pad = fake_bt.n_sent;
    for (int i = 0; i < 5; i++) { g_cs.joy_x = (uint8_t)(i * 40); run(40); rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms()); deliver(); }
    int pads = 0;
    for (int i = before_pad; i < fake_bt.n_sent; i++) pads += fake_bt.sent_len[i] == DW_LINK_PAD_BYTES;
    CHECK(pads == 0);
    g_cs = (dc_controller_state_t)DC_STATE_NEUTRAL;

    /* ST7789 fields from the same status */
    {
        static dw_tft_t tft;
        memset(&tft, 0, sizeof(tft));
        rv.sd = RX_SD_OK; rv.switching = false; rv.bank = 4;
        st = rx_store(4); st.saved_known = true; st.saved_at_ms = ms() - 12000; st.dirty = false;
        rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
        deliver();
        dw_tft_collect_local(&tft);
        dw_ui_state_t *s = dw_tft_state(&tft);
        CHECK(s->game.valid && s->game.title_known && strcmp(s->game.title, "Sonic Adventure") == 0);
        CHECK(strcmp(s->game.game_id, "HDR-0001") == 0 && s->game.bank == 4 && !s->game.switching);
        CHECK(s->sd.card == UI_SD_OK && s->sd.save == UI_SAVE_SAFE && s->sd.saved_known);
        /* switching: the target bank isn't called new, as nobody knows whether it is */
        CHECK(s->game.banks_used == 1u << 4);
        {
            dw_link_status_t sw; uint8_t m[DW_LINK_STATUS_BYTES]; uint32_t at;
            CHECK(dw_link_status(&sw, &at));
            const dw_link_status_t was = sw;
            sw.switching = true; sw.next_bank = 7;
            dw_link_status_encode(&sw, m); dw_link_on_data(m, sizeof(m));
            dw_tft_collect_local(&tft);
            CHECK(s->game.switching && s->game.next_bank == 7 && s->game.banks_used == (1u << 4 | 1u << 7));
            dw_link_status_encode(&was, m); dw_link_on_data(m, sizeof(m));
            dw_tft_collect_local(&tft);
            CHECK(!s->game.switching && s->game.banks_used == 1u << 4);
        }
        uint32_t ago = ms() - s->sd.saved_at_ms;
        CHECK(ago >= 12000 && ago < 13100);
        CHECK(strcmp(s->status.host, "receiver") == 0 && s->status.bt == UI_BT_CONNECTED);
        /* screen unit: the Maple box shows the receiver's side; the console is not polling it yet */
        CHECK(s->maple.main_dev == UI_DEV_SEARCHING && s->maple.slot1 == UI_DEV_EMPTY && s->maple.slot2 == UI_DEV_EMPTY);
        CHECK(s->link.latency_ms == -1 && s->link.reports_per_s == -1);
        /* the controller's battery comes over from the receiver, into the link box; dashes until the pad reports one */
        CHECK(s->link.show_pad_battery && s->link.pad_battery_pct == -1);
        rv.pad_battery = 192;                                   /* Bluepad32: 1 empty .. 255 full */
        rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
        deliver();
        dw_tft_collect_local(&tft);
        CHECK(s->link.pad_battery_pct == 75);
        rv.pad = RX_PAD_LINKING;                                /* pad gone: dashes again */
        rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
        deliver();
        dw_tft_collect_local(&tft);
        CHECK(s->link.pad_battery_pct == -1);
        rv.pad = RX_PAD_READY;

        /* the link box: a ping goes to the receiver, comes back in its status, and the mirror times the round trip */
        dw_link_task();
        CHECK(fake_bt.can_send_waiting && fake_bt.can_send_cid == DW_CID);
        controller_radio();                                     /* the ping reaches the receiver */
        now_us += 15000;
        rx_link_set_info(true, 125);                            /* console polling, pad sending 125 reports a second */
        rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
        deliver();
        CHECK(dw_link_latency_ms() == 15);
        dw_tft_collect_local(&tft);
        CHECK(s->link.latency_ms == 15 && s->link.reports_per_s == 125);
        CHECK(s->maple.main_dev == UI_DEV_CONTROLLER && s->maple.slot1 == UI_DEV_VMU && s->maple.slot2 == UI_DEV_RUMBLE);
        dw_link_task();                                         /* the next ping waits a second */
        CHECK(!fake_bt.can_send_waiting);
        now_us += 1000000;
        dw_link_task();
        CHECK(fake_bt.can_send_waiting && fake_bt.can_send_cid == DW_CID);
        controller_radio();
        now_us += 40000;
        rx_link_set_info(false, DW_LINK_RATE_UNKNOWN);          /* console off, no pad */
        rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
        deliver();
        dw_tft_collect_local(&tft);
        CHECK(s->link.latency_ms == 40 && s->link.reports_per_s == -1);
        CHECK(s->maple.main_dev == UI_DEV_SEARCHING && s->maple.slot1 == UI_DEV_EMPTY);

        st.dirty = true;                                        /* changes not on the card yet: not safe to power off */
        rx_link_publish(&rv, &st, "VMU/Sonic Adventure (HDR-0001)", ms());
        deliver();
        dw_tft_collect_local(&tft);
        CHECK(s->sd.save == UI_SAVE_WRITING);

        st.sd_available = false;
        rv.sd = RX_SD_NONE;
        rx_link_publish(&rv, &st, "", ms());
        deliver();
        dw_tft_collect_local(&tft);
        CHECK(s->sd.card == UI_SD_NO_CARD && s->game.valid && !s->game.title_known);
    }

    /* the channel closes: the receiver view falls back to "no link", and the last VMU picture goes with it */
    fake_bt_close();
    dw_link_on_closed();
    CHECK(!dw_link_connected());
    CHECK(dw_link_vmu() == NULL);
    run(200);
    {
        uint8_t want[RX_SCREEN_BYTES];
        rx_screen_view_t v = rx_view(NULL, RX_PAD_NONE, RX_SD_NONE, 0xFF);
        rx_screen_render(&v, want);
        CHECK(gram_equals(want));
    }
    /* the bank buttons do nothing without a link */
    rx_bank_sets = 0;
    next_down = true; run(50); next_down = false; run(60);
    controller_radio();
    CHECK(rx_bank_sets == 0);

    /* short press: back to the controller view */
    press(100);
    CHECK(dw_display_view() == DW_VIEW_CONTROLLER);
    run(200);
    CHECK(count_lit(0, 95, 0, 63) == ctl_lit);

    /* ST7789 back to "waiting for receiver" */
    {
        static dw_tft_t tft;
        memset(&tft, 0, sizeof(tft));
        dw_tft_collect_local(&tft);
        CHECK(!dw_tft_state(&tft)->game.valid && dw_tft_state(&tft)->sd.card == UI_SD_UNKNOWN);
    }

    /* an older receiver that only ever sends the 192-byte picture: the mirror shows the picture, crosses elsewhere */
    dw_link_on_open(DW_CID);
    uint8_t lcd2[192]; memset(lcd2, 0xAA, sizeof(lcd2));
    dw_link_on_vmu(lcd2);
    press(100);
    run(200);
    {
        uint8_t want[RX_SCREEN_BYTES];
        rx_screen_view_t v = rx_view(lcd2, RX_PAD_NONE, RX_SD_NONE, 0xFF);
        rx_screen_render(&v, want);
        CHECK(gram_equals(want));
    }
    /* junk on the channel is ignored */
    uint8_t junk[96]; memset(junk, 'D', sizeof(junk));
    dw_link_on_data(junk, sizeof(junk));
    dw_link_status_t ls;
    CHECK(!dw_link_status(&ls, NULL));

    /* no panel: harmless */
    panel_present = false;
    CHECK(!dw_display_init());
    run(50);
}

static void gauge_set(double pct, unsigned mv, double rate_pct_h)
{
    gauge_reg[0x04] = (uint16_t)(pct * 256.0);
    gauge_reg[0x02] = (uint16_t)(mv * 1000.0 / 78.125);
    gauge_reg[0x16] = (uint16_t)(int16_t)(rate_pct_h / 0.208);
}

static void test_battery(void)
{
    /* the gauge's numbers */
    dw_battery_t b = dw_battery_decode(0xC800, 0x5780, 50, false);
    CHECK(b.present && b.mv == 4000 && b.pct == 88 && b.rate_tenths == 104 && b.charging);
    CHECK(dw_battery_decode(0xC800, 0x6600, 0, false).pct == 100);             /* reads 102 % when full */
    CHECK(dw_battery_decode(0, 0, 0, false).pct == 0);
    CHECK(dw_battery_decode(0xC800, 0x5780, -60, false).rate_tenths == -125);  /* -12.5 %/h, discharging */
    CHECK(!dw_battery_decode(0xC800, 0x5780, -60, true).charging);
    CHECK(dw_battery_decode(0xC800, 0x5780, 5, true).charging);                /* hysteresis: still charging */
    CHECK(!dw_battery_decode(0xC800, 0x5780, 5, false).charging);              /* ... but doesn't start at that */
    CHECK(!dw_battery_decode(0xC800, 0x5780, 2, true).charging);

    /* no gauge: not present, the OLED's battery area stays empty, the colour screen shows dashes */
    gauge_present = false;
    panel_present = true;                               /* the previous test unplugged the OLED: a fresh start */
    dw_screen_init();
    dw_battery_init();
    CHECK(!dw_battery_get().present);
    if (dw_display_view() != DW_VIEW_CONTROLLER) press(100);
    CHECK(dw_display_view() == DW_VIEW_CONTROLLER);
    run(300);
    CHECK(count_lit(96, 127, 38, 63) == 0);
    static dw_tft_t tft;
    memset(&tft, 0, sizeof(tft));
    dw_tft_collect_local(&tft);
    CHECK(!dw_tft_state(&tft)->status.battery_known);
    /* ... and, for the first minutes, why: on the status bar */
    CHECK(dw_battery_get().diag == DW_BAT_DIAG_NO_REPLY);
    CHECK(strcmp(dw_tft_state(&tft)->status.name, "GAUGE") == 0 && strcmp(dw_tft_state(&tft)->status.detail, "no reply") == 0);
    bus_pullups = -1;                                   /* VIN not connected: its pull-ups drag the lines down */
    run(5100);
    CHECK(dw_battery_get().diag == DW_BAT_DIAG_SDA_LOW);
    bus_pullups = 0;                                    /* no board at all: the lines float */
    run(5100);
    CHECK(dw_battery_get().diag == DW_BAT_DIAG_NO_PULLUP);
    bus_pullups = 1;
    gauge_present = true; gauge_reg[0x08] = 0x1234;     /* something at 0x36, but not a MAX17048 */
    run(5100);
    CHECK(dw_battery_get().diag == DW_BAT_DIAG_BAD_ID && dw_battery_get().diag_value == 0x1234);
    gauge_present = false; gauge_reg[0x08] = 0x0012;
    run(5100);

    /* fitted later: found within 5 s */
    gauge_present = true;
    gauge_set(73.4, 3850, -9.0);
    run(5100);
    b = dw_battery_get();
    CHECK(b.present && b.pct == 73 && b.mv == 3850 && !b.charging);
    run(300);
    int lit73 = count_lit(96, 127, 38, 63);
    CHECK(lit73 > 30);
    shot("shots/5_controller_view_battery.pgm");
    dw_tft_collect_local(&tft);
    dw_ui_state_t *st = dw_tft_state(&tft);
    CHECK(st->status.battery_known && st->status.battery_pct == 73 && !st->status.charging);
    CHECK(st->status.name[0] == 0 && st->status.detail[0] == 0);   /* found: the status bar is back to normal */

    /* charging: "+" in front, the colour screen's bolt */
    gauge_set(74.0, 4050, 40.0);
    run(2100);
    CHECK(dw_battery_get().charging);
    run(300);
    CHECK(count_lit(96, 127, 38, 63) > lit73);
    shot("shots/6_controller_view_charging.pgm");
    dw_tft_collect_local(&tft);
    CHECK(st->status.charging && st->status.battery_pct == 74);

    /* unplugged: gone again, the area clears */
    gauge_present = false;
    run(2100);
    CHECK(!dw_battery_get().present);
    run(300);
    CHECK(count_lit(96, 127, 38, 63) == 0);
    press(100);                                         /* back to the receiver view, as the other tests leave it */
}

/* No gauge, a LiPo SHIM: the percentage from VSYS, charging whenever USB power is there */
static void test_shim(void)
{
    CHECK(dw_battery_pct_from_mv(3200) == 0 && dw_battery_pct_from_mv(4200) == 100);
    CHECK(dw_battery_pct_from_mv(3790) == 50 && dw_battery_pct_from_mv(3815) == 55 && dw_battery_pct_from_mv(4000) == 84);
    for (unsigned mv = 3000, last = 0; mv <= 4300; mv += 5)         /* never goes down as the voltage goes up */
    { unsigned p = dw_battery_pct_from_mv((uint16_t)mv); CHECK(p >= last && p <= 100); last = p; }

    gauge_present = false; bus_pullups = 0;             /* nothing on GP26/GP27 */
    power_ok = true; fake_vbus = false; fake_vsys = 3790;
    dw_screen_init();
    dw_battery_init();
    dw_battery_t b = dw_battery_get();
    CHECK(b.present && b.pct_known && b.source == DW_BAT_SRC_VSYS && b.pct == 50 && !b.charging);
    if (dw_display_view() != DW_VIEW_CONTROLLER) press(100);
    run(300);
    int lit50 = count_lit(96, 127, 38, 63);
    CHECK(lit50 > 30);
    shot("shots/7_controller_view_vsys.pgm");
    static dw_tft_t tft;
    memset(&tft, 0, sizeof(tft));
    dw_tft_collect_local(&tft);
    dw_ui_state_t *st = dw_tft_state(&tft);
    CHECK(st->status.battery_known && st->status.battery_pct == 50 && !st->status.charging);
    CHECK(st->status.name[0] == 0);                     /* a reading: no "GAUGE" note on the status bar */

    /* USB plugged in: VSYS is fed from it, so no percentage; the bolt */
    fake_vbus = true; fake_vsys = 4750;
    run(2100);
    b = dw_battery_get();
    CHECK(b.present && !b.pct_known && b.charging);
    dw_tft_collect_local(&tft);
    CHECK(!st->status.battery_known && st->status.charging);
    run(300);
    CHECK(count_lit(96, 127, 38, 63) > 10 && count_lit(96, 127, 38, 63) != lit50);
    shot("shots/8_controller_view_usb.pgm");

    /* unplugged: the average starts again from the battery's voltage, then follows it slowly */
    fake_vbus = false; fake_vsys = 4000;
    run(2100);
    b = dw_battery_get();
    CHECK(b.pct_known && !b.charging && b.pct == 84);
    fake_vsys = 3700;
    run(2100);
    CHECK(dw_battery_get().pct < 84 && dw_battery_get().pct > 70);      /* one step of the average, not a jump */
    run(120000);
    CHECK(dw_battery_get().pct == 28);
    dw_tft_collect_local(&tft);
    CHECK(st->status.battery_known && st->status.battery_pct == 28);

    /* after 3 minutes without a gauge it stops being looked for; VSYS goes on */
    int before = power_reads;
    run(200000);
    CHECK(power_reads > before + 90);
    gauge_present = true; bus_pullups = 1; gauge_set(60.0, 3800, 0);
    run(5000);
    CHECK(dw_battery_get().source == DW_BAT_SRC_VSYS);
    gauge_present = false; power_ok = false;
    press(100);
}

/* The OLED clears its whole picture when the view changes, so the battery must be drawn again on every visit to the
 * controller view, not only the first (it used to stay blank until the percentage changed). */
static void test_battery_after_view_switch(void)
{
    gauge_present = false; bus_pullups = 0; power_ok = true; fake_vbus = false; fake_vsys = 3790;
    dw_battery_init();
    if (dw_display_view() != DW_VIEW_CONTROLLER) press(100);
    run(300);
    int lit = count_lit(96, 127, 38, 63);
    CHECK(lit > 10);
    press(100); run(300);
    CHECK(dw_display_view() == DW_VIEW_RECEIVER);
    press(100); run(300);
    CHECK(dw_display_view() == DW_VIEW_CONTROLLER);
    CHECK(count_lit(96, 127, 38, 63) == lit);
    power_ok = false;
    press(100);
}

/* Low battery: LOW in the controller view, a blinking mark in the receiver view; neither while charging */
static void test_low_battery(void)
{
    gauge_present = false; bus_pullups = 0; power_ok = true; fake_vbus = false; fake_vsys = 3640;       /* about 14 % */
    dw_battery_init();
    if (dw_display_view() != DW_VIEW_CONTROLLER) press(100);
    run(300);
    CHECK(dw_battery_get().pct < DW_BATTERY_LOW_PCT);
    CHECK(count_lit(96, 127, 58, 62) > 15);
    shot("shots/9_controller_view_low.pgm");
    press(100);
    int on = 0, off = 0;
    for (int k = 0; k < 40; k++) { run(50); int n = count_lit(99, 104, 48, 55); if (n > 10) { if (!on) shot("shots/10_receiver_view_low.pgm"); on++; } else if (n == 0) off++; }
    CHECK(on > 10 && off > 10);
    fake_vbus = true; run(2500);
    for (int k = 0; k < 20; k++) { run(50); CHECK(count_lit(99, 104, 48, 55) == 0); }
    fake_vbus = false; power_ok = false;
}

/* The OLED drops out and comes back: it is set up again and shows the right picture, without a restart */
static void test_oled_recovers(void)
{
    uint8_t before[8][128];
    power_ok = false; dw_battery_init();
    if (dw_display_view() != DW_VIEW_CONTROLLER) press(100);
    run(400);
    memcpy(before, gram, sizeof(before));
    panel_present = false;
    button_down = true; run(100); button_down = false; run(60);     /* the view changes while the panel is away */
    CHECK(dw_display_view() == DW_VIEW_RECEIVER);
    run(10000);
    memset(gram, 0xA5, sizeof(gram)); panel_on = false;
    int tries = panel_tries;
    run(6100);
    CHECK(panel_tries - tries >= 1 && panel_tries - tries <= 3);    /* away: one short try every 3 s */
    press(100);                                                     /* back to the controller view */
    panel_present = true;
    run(3500);
    CHECK(panel_on && memcmp(before, gram, sizeof(before)) == 0);
}

/* The colour screen names the firmware version for the first seconds, then goes back to normal */
static void test_version_on_colour_screen(void)
{
    static dw_tft_t tft;
    uint64_t keep = now_us;
    now_us = 2000000;
    dw_tft_collect_local(&tft);
    CHECK(strcmp(dw_tft_state(&tft)->status.name, "VER") == 0 && strcmp(dw_tft_state(&tft)->status.detail, DW_FW_VERSION) == 0);
    now_us = keep;
    dw_tft_collect_local(&tft);
    CHECK(strcmp(dw_tft_state(&tft)->status.name, "VER") != 0);
}

/* The colour screen's "saved Ns ago". The save time is worked out on this unit's clock from the age the receiver sends,
 * so a save older than this unit's uptime lands "before zero" and the 32-bit time wraps. It must still be shown. */
static uint16_t sink_px[DW_UI_SCRATCH_PX], sd2_px[320 * 17];
static uint16_t *t_acquire(void *c, size_t n) { (void)c; CHECK(n <= DW_UI_SCRATCH_PX); return sink_px; }
static void t_flush(void *c, int x, int y, int w, int h, uint16_t *px)
{ (void)c; (void)x; if (y == 203) memcpy(sd2_px, px, (size_t)w * (size_t)h * 2); }
static void draw_saved(uint32_t now, bool known, uint32_t at, uint16_t out[320 * 17])
{
    static dw_ui_t ui;
    const dw_ui_sink_t sink = { t_acquire, t_flush, NULL };
    dw_ui_init(&ui, &sink);
    ui.state.game.valid = true;
    ui.state.sd.card = UI_SD_OK; ui.state.sd.save = UI_SAVE_SAFE;
    ui.state.sd.saved_known = known; ui.state.sd.saved_at_ms = at;
    dw_ui_task(&ui, now, 0);
    memcpy(out, sd2_px, sizeof(sd2_px));
}
static void test_saved_before_power_on(void)
{
    static uint16_t none[320 * 17], normal[320 * 17], wrapped[320 * 17];
    draw_saved(700000, false, 0, none);
    draw_saved(700000, true, 100000, normal);                       /* 10 minutes ago, this unit up for longer */
    draw_saved(10000, true, 10000u - 600000u, wrapped);             /* 10 minutes ago, this unit up for 10 s */
    CHECK(memcmp(none, normal, sizeof(none)) != 0);
    CHECK(memcmp(normal, wrapped, sizeof(none)) == 0);
    draw_saved(10000, true, 10050, wrapped);                        /* a moment in the future: not shown */
    CHECK(memcmp(none, wrapped, sizeof(none)) == 0);
}

int main(void)
{
    test_rotation();
    test_button();
    test_end_to_end();
    test_battery();
    test_shim();
    test_battery_after_view_switch();
    test_saved_before_power_on();
    test_low_battery();
    test_oled_recovers();
    test_version_on_colour_screen();
    printf("test_screen_link: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
