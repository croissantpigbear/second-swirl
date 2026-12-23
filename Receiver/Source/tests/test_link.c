/* test_link.c: the receiver's side of the mirror link (src/link/rx_link.c) against a fake BTstack, plus the shared
 * message format (src/link/dw_link_proto.h). */

#include <stdio.h>
#include <string.h>
#include "link/rx_link.h"
#include "fake_btstack.h"
#include "controller.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* ---- the two maple/vmu.h calls rx_link.c makes ---- */
static uint8_t g_bank = 0;
static int g_set_calls = 0;
uint8_t vmu_get_bank(void) { return g_bank; }
uint8_t vmu_port_step_base(void) { return g_bank; }

/* ...and controller.c's state read */
static dc_controller_state_t g_cs = DC_STATE_NEUTRAL;
void controller_state_read(dc_controller_state_t *dst) { *dst = g_cs; }
void vmu_set_bank(uint8_t b) { g_bank = b; g_set_calls++; }

static const void *DEV = (const void *)0x1234, *OTHER = (const void *)0x5678;
static const uint8_t ADDR[6] = { 1, 2, 3, 4, 5, 6 };

static rx_screen_view_t view(const uint8_t *vmu, uint8_t bank)
{
    rx_screen_view_t v;
    memset(&v, 0, sizeof(v));
    v.vmu = vmu; v.pad = RX_PAD_READY; v.sd = RX_SD_OK; v.bank = bank;
    return v;
}
static vmu_store_status_t store(uint8_t bank)
{
    vmu_store_status_t s;
    memset(&s, 0, sizeof(s));
    s.bank = bank; s.sd_available = true;
    return s;
}

static void test_proto(void)
{
    dw_link_status_t a, b;
    memset(&a, 0, sizeof(a));
    a.pad = DW_LINK_PAD_LINKING; a.sd = DW_LINK_SD_WRITING; a.bank = 7; a.next_bank = 8; a.switching = true; a.banks_known = true; a.banks_used = 0x215; a.notice = 2;
    a.sd_available = true; a.dirty = true; a.have_vmu = true; a.game_known = true; a.saved_age_s = 300;
    a.saves = 0x01020304; a.loads = 77;
    a.console_active = true; a.pad_reports_per_s = 250; a.ping_echo = 201;
    strcpy(a.game_id, "T-8101N"); strcpy(a.title, "Sonic Adventure");
    uint8_t m[DW_LINK_STATUS_BYTES];
    dw_link_status_encode(&a, m);
    CHECK(sizeof(m) != DW_LINK_VMU_BYTES);
    CHECK(dw_link_status_decode(m, sizeof(m), &b));
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    CHECK(!dw_link_status_decode(m, sizeof(m) - 1, &b));
    m[3] = 2; CHECK(!dw_link_status_decode(m, sizeof(m), &b)); m[3] = 1;
    /* from firmware before the console / rate / ping fields: those bytes are zero -> not talking, rate unknown, no echo */
    m[9] = 0; m[84] = m[85] = m[86] = 0;
    CHECK(dw_link_status_decode(m, sizeof(m), &b) && !b.console_active && b.pad_reports_per_s == DW_LINK_RATE_UNKNOWN &&
          b.ping_echo == 0 && b.bank == 7);
    a.pad_reports_per_s = DW_LINK_RATE_UNKNOWN; dw_link_status_encode(&a, m);
    CHECK(dw_link_status_decode(m, sizeof(m), &b) && b.pad_reports_per_s == DW_LINK_RATE_UNKNOWN && b.console_active);
    a.pad_reports_per_s = 0; dw_link_status_encode(&a, m);
    CHECK(dw_link_status_decode(m, sizeof(m), &b) && b.pad_reports_per_s == 0);         /* 0 a second is a real rate */
    m[0] = 'X'; CHECK(!dw_link_status_decode(m, sizeof(m), &b)); m[0] = 'D';

    /* a full-length title has no NUL and still decodes to 48 characters; odd bytes become '?' */
    memset(a.title, 'A', DW_LINK_TITLE_MAX); a.title[DW_LINK_TITLE_MAX] = 0; a.title[3] = (char)0xC3;
    dw_link_status_encode(&a, m);
    CHECK(dw_link_status_decode(m, sizeof(m), &b));
    CHECK(strlen(b.title) == DW_LINK_TITLE_MAX && b.title[3] == '?');
    /* out-of-range numbers are made safe */
    m[6] = 200; m[4] = 9; m[5] = 99;
    CHECK(dw_link_status_decode(m, sizeof(m), &b) && b.bank == 0 && b.pad == DW_LINK_PAD_NONE && b.sd == DW_LINK_SD_NONE);

    dw_link_pad_t pa = { 0x0F0Bu, 1, 2, 3, 4, 5, 6 }, pb;
    uint8_t pm[DW_LINK_PAD_BYTES];
    dw_link_pad_encode(&pa, pm);
    CHECK(dw_link_pad_decode(pm, sizeof(pm), &pb) && memcmp(&pa, &pb, sizeof(pa)) == 0);
    CHECK(!dw_link_pad_decode(pm, sizeof(pm) - 1, &pb));
    CHECK(sizeof(pm) != DW_LINK_VMU_BYTES && sizeof(pm) != DW_LINK_STATUS_BYTES && sizeof(pm) != DW_LINK_CMD_BYTES);
    CHECK(DW_LINK_BTN_A == DC_BTN_A && DW_LINK_BTN_Z == DC_BTN_Z && DW_LINK_BTN_D == DC_BTN_D && DW_LINK_BTN_RIGHT == DC_BTN_DPAD_RIGHT);
    uint8_t c[DW_LINK_CMD_BYTES];
    dw_link_cmd_encode(DW_LINK_CMD_NEXT_BANK, c);
    CHECK(dw_link_cmd_decode(c, sizeof(c)) == DW_LINK_CMD_NEXT_BANK);
    CHECK(dw_link_cmd_decode(c, sizeof(c) - 1) == 0);
    c[2] = 'S'; CHECK(dw_link_cmd_decode(c, sizeof(c)) == 0);
    dw_link_cmd_encode_arg(DW_LINK_CMD_PING, 0xA5, c);
    CHECK(dw_link_cmd_decode(c, sizeof(c)) == DW_LINK_CMD_PING && dw_link_cmd_arg(c) == 0xA5);

    char id[17], t[49];
    CHECK(dw_link_split_game_dir("VMU/Sonic Adventure (T-8101N)", id, sizeof(id), t, sizeof(t)));
    CHECK(strcmp(id, "T-8101N") == 0 && strcmp(t, "Sonic Adventure") == 0);
    CHECK(dw_link_split_game_dir("VMU/Shenmue (Disc 1) (MK-51059)", id, sizeof(id), t, sizeof(t)));
    CHECK(strcmp(id, "MK-51059") == 0 && strcmp(t, "Shenmue (Disc 1)") == 0);
    CHECK(dw_link_split_game_dir("VMU/T-1234", id, sizeof(id), t, sizeof(t)) && strcmp(id, "T-1234") == 0 && t[0] == 0);
    CHECK(dw_link_split_game_dir("VMU/openMenu (openmenu)", id, sizeof(id), t, sizeof(t)) && strcmp(t, "openMenu") == 0);
    CHECK(!dw_link_split_game_dir("", id, sizeof(id), t, sizeof(t)) && id[0] == 0 && t[0] == 0);
    CHECK(!dw_link_split_game_dir(NULL, id, sizeof(id), t, sizeof(t)));
    CHECK(dw_link_split_game_dir("VMU/A very long title that goes on and on and on and on and on (ABCDEFGHIJKLMNOPQRS)",
                                 id, sizeof(id), t, sizeof(t)));
    CHECK(strlen(id) == 16 && strlen(t) == 48);

    /* the receiver's screen states have the numbers the controller expects */
    CHECK((int)RX_PAD_READY == (int)DW_LINK_PAD_READY && (int)RX_PAD_LINKING == (int)DW_LINK_PAD_LINKING);
    CHECK((int)RX_SD_ERROR == (int)DW_LINK_SD_ERROR && (int)RX_SD_READING == (int)DW_LINK_SD_READING);
    CHECK((int)RX_SD_UNSAVED == (int)DW_LINK_SD_UNSAVED && (int)RX_SD_WRITING == (int)DW_LINK_SD_WRITING);
}

static void test_build_status(void)
{
    uint8_t img[192] = { 1 };
    rx_screen_view_t v = view(img, 4);
    v.sd = RX_SD_READING; v.switching = true; v.next_bank = 5;
    vmu_store_status_t st = store(4);
    st.dirty = true; st.saved_known = true; st.saved_at_ms = 1000; st.saves = 3; st.loads = 9;
    dw_link_status_t s;
    rx_link_build_status(&v, &st, "VMU/Crazy Taxi (MK-51035)", 62500, &s);
    CHECK(s.pad == DW_LINK_PAD_READY && s.sd == DW_LINK_SD_READING && s.bank == 4 && s.switching && s.next_bank == 5);
    CHECK(s.sd_available && s.dirty && !s.sd_error && s.have_vmu && s.saves == 3 && s.loads == 9);
    CHECK(s.saved_age_s == 61);
    CHECK(s.game_known && strcmp(s.title, "Crazy Taxi") == 0 && strcmp(s.game_id, "MK-51035") == 0);

    v.vmu = NULL; st.saved_known = false;
    rx_link_build_status(&v, &st, "", 62500, &s);
    CHECK(!s.have_vmu && s.saved_age_s == DW_LINK_SAVED_AGE_UNKNOWN && !s.game_known);

    st.saved_known = true; st.saved_at_ms = 0;
    rx_link_build_status(&v, &st, "", 0xFFFFFFF0u, &s);      /* very old save: clamped, never "unknown" */
    CHECK(s.saved_age_s == DW_LINK_SAVED_AGE_UNKNOWN - 1);
}

static void test_link(void)
{
    fake_bt_reset();
    uint8_t img[192], img2[192];
    for (int i = 0; i < 192; i++) { img[i] = (uint8_t)i; img2[i] = (uint8_t)(255 - i); }
    rx_screen_view_t v = view(img, 2);
    vmu_store_status_t st = store(2);

    /* other gamepads are left alone */
    rx_link_device_ready(DEV, ADDR, "Xbox Wireless Controller");
    CHECK(fake_bt.creates == 0);

    /* nothing goes out before a channel exists */
    rx_link_publish(&v, &st, "", 0);
    CHECK(fake_bt.can_send_requests == 0 && fake_bt.n_sent == 0);

    /* Dreamwave: open on PSM 0x1003 to its address */
    rx_link_device_ready(DEV, ADDR, "Second Swirl Mirror");
    CHECK(fake_bt.creates == 1 && fake_bt.psm == 0x1003 && memcmp(fake_bt.addr, ADDR, 6) == 0);
    CHECK(!rx_link_is_open());
    rx_link_device_ready(OTHER, ADDR, "Dreamwave Controller");      /* one at a time */
    CHECK(fake_bt.creates == 1);
    rx_link_publish(&v, &st, "", 0);                                  /* still opening */
    CHECK(fake_bt.can_send_requests == 0);
    CHECK(!rx_link_is_dreamwave(DEV, ""));                            /* not until it accepts the channel */
    CHECK(rx_link_is_dreamwave(OTHER, "Second Swirl Mirror"));        /* by name */
    CHECK(rx_link_is_dreamwave(OTHER, "Dreamwave Controller"));       /* the name before the rename */
    CHECK(!rx_link_is_dreamwave(OTHER, "DualSense Wireless Controller"));
    CHECK(!rx_link_is_dreamwave(OTHER, NULL));

    fake_bt_open(ERROR_CODE_SUCCESS);
    CHECK(rx_link_is_open());
    CHECK(rx_link_is_dreamwave(DEV, ""));                             /* it accepted: Dreamwave even with no name */
    CHECK(!rx_link_is_dreamwave(OTHER, ""));
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 0);
    CHECK(fake_bt.can_send_requests == 1);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == 2);
    CHECK(fake_bt.sent_len[0] == 192 && memcmp(fake_bt.sent[0], img, 192) == 0);     /* the picture first */
    dw_link_status_t s;
    CHECK(fake_bt.sent_len[1] == 96 && dw_link_status_decode(fake_bt.sent[1], 96, &s));
    CHECK(s.bank == 2 && s.have_vmu && strcmp(s.title, "Rez") == 0 && strcmp(s.game_id, "HDR-0172") == 0);
    CHECK(fake_bt.sent_cid[0] == fake_bt.next_cid);

    /* nothing changed: nothing sent */
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 10);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == 2);

    /* bank changes: status only */
    v.bank = 3; st.bank = 3;
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 20);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == 3 && fake_bt.sent_len[2] == 96);
    CHECK(dw_link_status_decode(fake_bt.sent[2], 96, &s) && s.bank == 3);

    /* the picture changes: picture only */
    v.vmu = img2;
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 30);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == 4 && fake_bt.sent_len[3] == 192 && memcmp(fake_bt.sent[3], img2, 192) == 0);

    /* several changes before the radio is free: only the latest of each goes */
    v.bank = 4; rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 40);
    v.bank = 5; rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 50);
    v.vmu = img; rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 60);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == 6 && fake_bt.sent_len[4] == 192 && fake_bt.sent_len[5] == 96);
    CHECK(dw_link_status_decode(fake_bt.sent[5], 96, &s) && s.bank == 5);

    /* "next bank" from the controller */
    g_bank = 9; g_set_calls = 0;
    uint8_t c[8];
    dw_link_cmd_encode(DW_LINK_CMD_NEXT_BANK, c);
    fake_bt_data(c, 8);
    CHECK(g_set_calls == 1 && g_bank == 0);
    dw_link_cmd_encode(DW_LINK_CMD_PREV_BANK, c);
    fake_bt_data(c, 8);                                               /* 0 -> 9 */
    CHECK(g_set_calls == 2 && g_bank == 9);
    fake_bt_data(c, 8);
    CHECK(g_set_calls == 3 && g_bank == 8);
    g_bank = 0; g_set_calls = 1;
    dw_link_cmd_encode(DW_LINK_CMD_NEXT_BANK, c);
    c[3] = 9; fake_bt_data(c, 8);                                     /* unknown version: ignored */
    fake_bt_data(img, 192);                                           /* not a command: ignored */
    CHECK(g_set_calls == 1);

    /* a ping from the mirror comes back in the next status, with what the receiver measures */
    int n0 = fake_bt.n_sent;
    dw_link_cmd_encode_arg(DW_LINK_CMD_PING, 7, c);
    fake_bt_data(c, 8);
    CHECK(g_set_calls == 1);                                          /* not a bank command */
    rx_link_set_info(true, 63);
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 65);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == n0 + 1 && fake_bt.sent_len[n0] == 96);
    CHECK(dw_link_status_decode(fake_bt.sent[n0], 96, &s) && s.ping_echo == 7 && s.console_active && s.pad_reports_per_s == 63);
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 66);               /* same echo, same info: nothing new */
    fake_bt_pump();
    CHECK(fake_bt.n_sent == n0 + 1);
    rx_link_set_info(false, DW_LINK_RATE_UNKNOWN);
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 67);
    fake_bt_pump();
    CHECK(dw_link_status_decode(fake_bt.sent[n0 + 1], 96, &s) && !s.console_active && s.pad_reports_per_s == DW_LINK_RATE_UNKNOWN);
    dw_link_cmd_encode(DW_LINK_CMD_NEXT_BANK, c);

    /* channel closes: quiet until it opens again, then everything is sent again */
    fake_bt_close();
    CHECK(!rx_link_is_open());
    int before = fake_bt.n_sent;
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 70);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == before);
    fake_bt_data(c, 8);
    CHECK(g_set_calls == 1);

    rx_link_device_ready(DEV, ADDR, "Second Swirl Mirror");
    CHECK(fake_bt.creates == 2);
    fake_bt_open(ERROR_CODE_SUCCESS);
    rx_link_publish(&v, &st, "VMU/Rez (HDR-0172)", 80);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == before + 2);
    CHECK(dw_link_status_decode(fake_bt.sent[before + 1], 96, &s) && s.ping_echo == 0);   /* a new channel: no old echo */

    /* the gamepad disconnects */
    rx_link_device_gone(OTHER);
    CHECK(rx_link_is_open());
    rx_link_device_gone(DEV);
    CHECK(!rx_link_is_open());

    /* a controller without the channel refuses it: back to idle, and the next one can try */
    rx_link_device_ready(DEV, ADDR, "");                              /* name not read yet: try */
    CHECK(fake_bt.creates == 3);
    fake_bt_open(0x42);
    CHECK(!rx_link_is_open());
    rx_link_device_ready(OTHER, ADDR, "Dreamwave Controller");
    CHECK(fake_bt.creates == 4);

    /* no picture yet: status only */
    fake_bt_open(ERROR_CODE_SUCCESS);
    before = fake_bt.n_sent;
    v.vmu = NULL;
    rx_link_publish(&v, &st, "", 90);
    fake_bt_pump();
    CHECK(fake_bt.n_sent == before + 1 && fake_bt.sent_len[before] == 96);
    CHECK(dw_link_status_decode(fake_bt.sent[before], 96, &s) && !s.have_vmu && !s.game_known);
}

static int count_len(int from, uint16_t len) { int n = 0; for (int i = from; i < fake_bt.n_sent; i++) n += fake_bt.sent_len[i] == len; return n; }

static void test_pad_stream(void)
{
    rx_link_device_gone(DEV); rx_link_device_gone(OTHER);           /* start from no channel */
    fake_bt_reset();
    rx_screen_view_t v = view(NULL, 1);
    vmu_store_status_t st = store(1);
    rx_link_device_ready(DEV, ADDR, "Second Swirl Mirror");
    fake_bt_open(ERROR_CODE_SUCCESS);
    uint32_t t = 1000;
    rx_link_publish(&v, &st, "", t); fake_bt_pump();
    int base = fake_bt.n_sent;

    /* not asked for: no controller state, however it changes */
    g_cs.joy_x = 200;
    for (int i = 0; i < 10; i++) { t += 20; rx_link_publish(&v, &st, "", t); fake_bt_pump(); }
    CHECK(count_len(base, DW_LINK_PAD_BYTES) == 0);

    /* asked for: the current state at once */
    uint8_t c[8];
    dw_link_cmd_encode(DW_LINK_CMD_PAD_STREAM_ON, c); fake_bt_data(c, 8);
    t += 20; rx_link_publish(&v, &st, "", t); fake_bt_pump();
    CHECK(count_len(base, DW_LINK_PAD_BYTES) == 1);
    dw_link_pad_t pad;
    CHECK(dw_link_pad_decode(fake_bt.sent[fake_bt.n_sent - 1], DW_LINK_PAD_BYTES, &pad));
    CHECK(pad.joy_x == 200 && pad.joy_y == 0x80 && pad.buttons == DC_BUTTONS_RELEASED);

    /* unchanged: nothing more */
    base = fake_bt.n_sent;
    for (int i = 0; i < 10; i++) { t += 20; rx_link_publish(&v, &st, "", t); fake_bt_pump(); }
    CHECK(fake_bt.n_sent == base);

    /* changing every 20 ms: at most one per 33 ms, and the last state always gets there */
    for (int i = 0; i < 50; i++) { g_cs.joy_x = (uint8_t)i; t += 20; rx_link_publish(&v, &st, "", t); fake_bt_pump(); }
    int n = count_len(base, DW_LINK_PAD_BYTES);
    CHECK(n >= 20 && n <= 26);                                        /* 1000 ms / 40 ms ~ 25 */
    t += 40; rx_link_publish(&v, &st, "", t); fake_bt_pump();
    CHECK(dw_link_pad_decode(fake_bt.sent[fake_bt.n_sent - 1], DW_LINK_PAD_BYTES, &pad) && pad.joy_x == 49);

    /* a button press: active low, as the Dreamcast gets it */
    g_cs.buttons = (uint16_t)(DC_BUTTONS_RELEASED & ~DC_BTN_A);
    t += 40; rx_link_publish(&v, &st, "", t); fake_bt_pump();
    CHECK(dw_link_pad_decode(fake_bt.sent[fake_bt.n_sent - 1], DW_LINK_PAD_BYTES, &pad));
    CHECK((pad.buttons & DW_LINK_BTN_A) == 0 && (pad.buttons & DW_LINK_BTN_B) != 0);

    /* a status change at the same time: both arrive, controller state first */
    v.bank = 2; st.bank = 2; g_cs.joy_y = 10;
    base = fake_bt.n_sent;
    t += 40; rx_link_publish(&v, &st, "", t); fake_bt_pump();
    CHECK(fake_bt.n_sent == base + 2 && fake_bt.sent_len[base] == DW_LINK_PAD_BYTES && fake_bt.sent_len[base + 1] == DW_LINK_STATUS_BYTES);

    /* stop */
    dw_link_cmd_encode(DW_LINK_CMD_PAD_STREAM_OFF, c); fake_bt_data(c, 8);
    base = fake_bt.n_sent;
    for (int i = 0; i < 10; i++) { g_cs.joy_x = (uint8_t)(100 + i); t += 40; rx_link_publish(&v, &st, "", t); fake_bt_pump(); }
    CHECK(count_len(base, DW_LINK_PAD_BYTES) == 0);

    /* asked for again, then the channel closes and reopens: off until asked again */
    dw_link_cmd_encode(DW_LINK_CMD_PAD_STREAM_ON, c); fake_bt_data(c, 8);
    fake_bt_close();
    rx_link_device_ready(DEV, ADDR, "Second Swirl Mirror");
    fake_bt_open(ERROR_CODE_SUCCESS);
    base = fake_bt.n_sent;
    for (int i = 0; i < 5; i++) { g_cs.joy_x = (uint8_t)(i * 9); t += 40; rx_link_publish(&v, &st, "", t); fake_bt_pump(); }
    CHECK(count_len(base, DW_LINK_PAD_BYTES) == 0);
    rx_link_device_gone(DEV);
    g_cs = (dc_controller_state_t)DC_STATE_NEUTRAL;
}

int main(void)
{
    test_proto();
    test_build_status();
    test_link();
    test_pad_stream();
    printf("test_link: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
