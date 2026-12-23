// bt.c — Bluetooth backend for bt2maple using Bluepad32
//
// Bluepad32 abstracts PS3/PS4/PS5/Xbox/Switch Pro/8BitDo controllers
// through a single platform-callback API built on top of BTstack + CYW43.
//
// This file provides the uni_platform implementation and wires it into the
// project's controller_state / hid_map layer.
//
// Two kinds of code live here, both on core 1:
//   - the platform_... callbacks: called by Bluepad32 from a background interrupt whenever something arrives. They must be quick.
//   - the bt_service_... functions: called in turn from the loop at the end of bt_init(). They may be slow (the SD card is saved
//     in the same loop); Bluetooth goes on in the interrupt meanwhile.
// Anything both of them use is read and written with the "async context lock" held, which keeps the interrupt out.

#include "bt.h"
#include "hid_map.h"
#include "controller.h"

#include <pico/stdlib.h>
#include <pico/cyw43_arch.h>

// Bluepad32 master header — pulls in uni_platform, uni_hid_device, uni_gamepad, etc.
#include <uni.h>

#include <stdio.h>
#include <string.h>

// VMU storage (SD card) and the OLED status screen run in this core's thread loop, never on the Maple core.
#include "maple/vmu_port.h"
#include "display/rx_screen.h"
#include "link/rx_link.h"
#include "config.h"                 // PIN_MODE_BTN
#include "pico/stdio/driver.h"
#include "hardware/sync.h"
#define VMU_SERVICE_PERIOD_MS 20

// ── Forward declarations ───────────────────────────────────────────────────────
struct uni_platform* get_bt2maple_platform(void);

// ── Diagnostics ───────────────────────────────────────────────────────────────
// LED blink patterns (requires CYW43 to be initialised first):
//   2 blinks = cyw43_arch_init() succeeded
//   3 blinks = platform registered, about to call uni_init()
//   solid    = scanning for controllers
//   2 blinks = a BT device was discovered during inquiry (may repeat)
//   1 blink  = BT link established (controller physically connected)
//   5 blinks = HID negotiated — controller fully ready
//   solid    = active / receiving input

// Blink LED n times rapidly for diagnostics. Only queues the blinks: they are played by bt_service_led() in the service
// loop. (MapleSyrup slept here, inside the Bluetooth callbacks, which stopped all Bluetooth processing for up to 1.5 s
// while a pad connected.)
static volatile int s_led_queued;
static void led_blink(int n) {
    s_led_queued += n;
}

// Plays queued blinks (100 ms on, 100 ms off each, then 500 ms pause) without blocking, then leaves the LED solid
static void bt_service_led(uint32_t now) {
    static int phase;                                    // 0 idle; 1 on; 2 off; 3 pause
    static uint32_t until;
    if (phase && (int32_t)(now - until) < 0) return;
    switch (phase) {
    case 0:
        if (s_led_queued <= 0) return;
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1); phase = 1; until = now + 100; break;
    case 1:
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0); phase = 2; until = now + 100; break;
    case 2:
        if (--s_led_queued > 0) { cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1); phase = 1; until = now + 100; }
        else { phase = 3; until = now + 500; }
        break;
    default:
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1); phase = 0; break;      // solid = ready / active
    }
}

// ── Which pad drives the console ──────────────────────────────────────────────
// Every connected pad feeds the same Dreamcast controller. A Dreamwave unit is mostly used as the VMU screen next to a
// PS5 or other pad, so while any other pad is connected, input from a Dreamwave is ignored (it also goes quiet by itself
// when no Dreamcast controller is plugged into it). BTstack context only.
#define BT_MAX_PADS 4
static const uni_hid_device_t *s_pads[BT_MAX_PADS];

static void pad_add(const uni_hid_device_t *d) {
    for (int i = 0; i < BT_MAX_PADS; i++) if (s_pads[i] == d) return;
    for (int i = 0; i < BT_MAX_PADS; i++) if (!s_pads[i]) { s_pads[i] = d; return; }
}
static void pad_remove(const uni_hid_device_t *d) {
    for (int i = 0; i < BT_MAX_PADS; i++) if (s_pads[i] == d) s_pads[i] = NULL;
}
// Decided each time (not at connect), since the Dreamwave channel opens a moment after the pad is ready
static bool other_pad_connected(const uni_hid_device_t *d) {
    for (int i = 0; i < BT_MAX_PADS; i++)
        if (s_pads[i] && s_pads[i] != d && !rx_link_is_dreamwave(s_pads[i], s_pads[i]->name)) return true;
    return false;
}

// Searching for new controllers (Bluetooth inquiry and LE scan) takes the radio away from the connected pads for a few
// seconds at a time, so their reports arrive late and in bursts: let go of the stick during a search and the console keeps
// seeing the old direction until the late reports arrive. So the receiver searches only while no gamepad is connected,
// or for BT_PAIR_WINDOW_MS after a tap of the config button (GP22) to pair another one. Paired pads (and the Dreamwave
// screen unit) reconnect by themselves without it. Decided in the service loop with the BTstack lock held.
#define BT_PAIR_WINDOW_MS 60000
static uint32_t s_pair_until_ms;                     // pairing window open until then (0 = closed)
static volatile bool     s_searching;                // as last decided by bt_service_scanning (for the screen)
static volatile uint32_t s_pair_left_ms;             // time left in the pairing-button window then (0 = closed)
bool     bt_searching(void)         { return s_searching; }
uint32_t bt_pair_window_left_ms(void) { return s_pair_left_ms; }
static volatile bool s_bt_ready;                     // Bluepad32 finished starting (on_init_complete)
static uint32_t s_last_report_ms, s_report_gap_max_ms;
// After a gap of a second or more between reports: what the pad last said before it, and what it said after (raw stick
// from Bluepad32 and what the Dreamcast is sent), to tell a lost "released" report from a mistake in the mapping.
typedef struct { uint32_t at_ms, gap_ms; int16_t raw_x0, raw_y0, raw_x1, raw_y1; uint8_t dc_x0, dc_y0, dc_x1, dc_y1; } gap_note_t;
static gap_note_t s_gap_note;
static volatile uint32_t s_gap_note_seq;
static int16_t s_last_raw_x, s_last_raw_y;
static uint8_t s_last_dc_x = 128, s_last_dc_y = 128;
static uint32_t s_ev_connected, s_ev_ready, s_ev_disconnected;   // Bluetooth events, for the Maple log
static uint32_t s_disc_n;                               // devices found while searching, and the latest one
static uint16_t s_disc_cod;
static char     s_disc_name[32];
static uint8_t  s_disc_addr[6];

// A 10 ms BTstack timer that measures how late it runs: if Bluetooth processing on this core is held up, it shows here
// (whatever the pad), apart from a radio link that drops out, which shows as report gaps with no lateness.
#define BT_PROBE_MS 10
static btstack_timer_source_t s_probe;
static uint32_t s_probe_due_ms, s_probe_late_max_ms;
static void probe_handler(btstack_timer_source_t *ts) {
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if (s_probe_due_ms && now - s_probe_due_ms > s_probe_late_max_ms && (int32_t)(now - s_probe_due_ms) > 0)
        s_probe_late_max_ms = now - s_probe_due_ms;
    s_probe_due_ms = now + BT_PROBE_MS;
    btstack_run_loop_set_timer(ts, BT_PROBE_MS);
    btstack_run_loop_add_timer(ts);
}

static bool real_pad_connected(void) {
    for (int i = 0; i < BT_MAX_PADS; i++)
        if (s_pads[i] && !rx_link_is_dreamwave(s_pads[i], s_pads[i]->name)) return true;
    return false;
}

static void bt_service_scanning(async_context_t *ctx, uint32_t now) {
    static uint32_t next_check;
    // Not before Bluetooth is up: a search started earlier fails inside the controller while Bluepad32 still marks itself
    // as searching, so its own start in on_init_complete is skipped and classic (PS4/PS5) controllers are never found.
    if (!s_bt_ready) return;
    if ((int32_t)(now - next_check) < 0) return;
    next_check = now + 250;
    async_context_acquire_lock_blocking(ctx);
    bool window = s_pair_until_ms && (int32_t)(s_pair_until_ms - now) > 0;
    if (!window) s_pair_until_ms = 0;
    bool want = window || !real_pad_connected();
    s_searching = want;
    s_pair_left_ms = window ? s_pair_until_ms - now : 0;
    if (want != uni_bt_is_scanning()) {
        if (want) uni_bt_start_scanning_and_autoconnect_unsafe();
        else uni_bt_stop_scanning_unsafe();
        maple_port_log_note("[bt] %s searching for new controllers%s", want ? "started" : "stopped",
                            want ? (window ? " (pairing button)" : " (no controller connected)") : "");
    }
    async_context_release_lock(ctx);
}

// ── Platform callbacks ─────────────────────────────────────────────────────────

static void platform_init(int argc, const char** argv) {
    (void)argc; (void)argv;
    printf("[bt] Bluepad32 platform init\n");
}

static void platform_on_init_complete(void) {
    printf("[bt] Bluepad32 init complete — starting scan\n");
    // CRITICAL: must call this or Bluepad32 never discovers controllers
    uni_bt_start_scanning_and_autoconnect_unsafe();
    s_bt_ready = true;
    btstack_run_loop_set_timer_handler(&s_probe, probe_handler);
    probe_handler(&s_probe);                            // start the lateness probe
    // Pairings are kept across restarts, so controllers reconnect straight away. To forget them all (a controller that
    // will not re-pair), hold the config button (GP22) to GND for 3 seconds while running; see bt_service_config_button().
    printf("[bt] scanning started — LED solid\n");
    // LED solid = scanning/ready
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
}

static uni_error_t platform_on_device_discovered(bd_addr_t addr, const char* name,
                                                   uint16_t cod, uint8_t rssi) {
    (void)addr; (void)rssi;
    printf("[bt] device discovered: %s (cod=0x%04x)\n", name ? name : "unknown", cod);
    s_disc_n++;
    s_disc_cod = cod;
    snprintf(s_disc_name, sizeof(s_disc_name), "%s", name && name[0] ? name : "(no name yet)");
    memcpy(s_disc_addr, addr, 6);
    // 2 rapid blinks = a BT device was discovered during inquiry
    led_blink(2);
    // Filter keyboards (matching official example behaviour)
    if (((cod & UNI_BT_COD_MINOR_MASK) & UNI_BT_COD_MINOR_KEYBOARD) == UNI_BT_COD_MINOR_KEYBOARD) {
        printf("[bt] ignoring keyboard\n");
        return UNI_ERROR_IGNORE_DEVICE;
    }
    return UNI_ERROR_SUCCESS;
}

static void platform_on_device_connected(uni_hid_device_t* d) {
    (void)d;
    rx_screen_pad_connected(d);
    s_ev_connected++;
    printf("[bt] device connected — 1 blink\n");
    // 1 blink = BT link established (but HID not yet negotiated)
    led_blink(1);
}

static void platform_on_device_disconnected(uni_hid_device_t* d) {
    // The mirror beside another pad drives nothing. Its going must not let go of what is held on the pad: an Xbox pad only
    // reports changes, so the game would see everything released until the next one. (Asked before it is forgotten below.)
    bool only_the_screen = rx_link_is_dreamwave(d, d->name) && other_pad_connected(d);
    rx_screen_pad_disconnected(d);
    s_ev_disconnected++;
    rx_link_device_gone(d);
    pad_remove(d);
    if (only_the_screen) {
        printf("[bt] mirror disconnected\n");
        return;
    }
    s_last_report_ms = 0;                               // a gap while disconnected is not a late report
    printf("[bt] device disconnected\n");
    dc_controller_state_t neutral = DC_STATE_NEUTRAL;
    controller_state_update(&neutral);
    controller_set_rapid_fire(0, 0);
}

static uni_error_t platform_on_device_ready(uni_hid_device_t* d) {
    (void)d;
    rx_screen_pad_ready(d);
    s_ev_ready++;
    // A Dreamwave controller with a screen: open the extra channel for the VMU picture and status (others refuse it)
    rx_link_device_ready(d, d->conn.btaddr, d->name);
    pad_add(d);
    printf("[bt] device ready (type=%d)\n", d->controller_type);
    // 5 rapid blinks = controller paired and ready
    led_blink(5);
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1); // solid = active
    return UNI_ERROR_SUCCESS;
}

static void platform_on_controller_data(uni_hid_device_t* d, uni_controller_t* ctl) {
    // Only handle gamepads
    if (ctl->klass != UNI_CONTROLLER_CLASS_GAMEPAD) return;
    // A Dreamwave next to another pad is the VMU screen: the other pad drives the console
    if (rx_link_is_dreamwave(d, d->name) && other_pad_connected(d)) return;

    // How evenly the reports arrive (PS4/PS5/Switch pads send a steady stream, so a long gap is the radio being busy)
    uint32_t now_ms = to_ms_since_boot(get_absolute_time());
    if (s_last_report_ms && now_ms - s_last_report_ms > s_report_gap_max_ms) s_report_gap_max_ms = now_ms - s_last_report_ms;

    // Map gamepad inputs → Dreamcast controller state
    dc_controller_state_t state = DC_STATE_NEUTRAL;
    hid_map_set_deadzone_floor(hid_map_deadzone_for_type(d->controller_type));   // bigger for Xbox pads
    hid_map_gamepad(&ctl->gamepad, &state);
    controller_state_update(&state);
    rx_screen_pad_report(d->name, ctl->battery);

    // s_last_report_ms is still the previous report here. Noted: any gap of 1 s, or 150 ms if the stick was not centred
    bool was_pushed = s_last_dc_x < 118 || s_last_dc_x > 138 || s_last_dc_y < 118 || s_last_dc_y > 138;
    if (s_last_report_ms && (now_ms - s_last_report_ms >= 1000 || (was_pushed && now_ms - s_last_report_ms >= 150))) {
        s_gap_note.at_ms = now_ms;
        s_gap_note.gap_ms = now_ms - s_last_report_ms;
        s_gap_note.raw_x0 = s_last_raw_x; s_gap_note.raw_y0 = s_last_raw_y;
        s_gap_note.dc_x0 = s_last_dc_x;   s_gap_note.dc_y0 = s_last_dc_y;
        s_gap_note.raw_x1 = (int16_t)ctl->gamepad.axis_x; s_gap_note.raw_y1 = (int16_t)ctl->gamepad.axis_y;
        s_gap_note.dc_x1 = state.joy_x;   s_gap_note.dc_y1 = state.joy_y;
        s_gap_note_seq++;
    }
    s_last_raw_x = (int16_t)ctl->gamepad.axis_x; s_last_raw_y = (int16_t)ctl->gamepad.axis_y;
    s_last_dc_x = state.joy_x; s_last_dc_y = state.joy_y;
    s_last_report_ms = now_ms;

    // Rumble goes to the pad from the service loop (bt_service_rumble), not from here: Xbox pads only report on change.
}

static const uni_property_t* platform_get_property(uni_property_idx_t idx) {
    (void)idx;
    return NULL;
}

static void platform_on_oob_event(uni_platform_oob_event_t event, void* data) {
    (void)data;
    (void)event;
}

// ── Platform descriptor ────────────────────────────────────────────────────────

static struct uni_platform s_platform = {
    .name                 = "second-swirl",
    .init                 = platform_init,
    .on_init_complete     = platform_on_init_complete,
    .on_device_discovered = platform_on_device_discovered,
    .on_device_connected  = platform_on_device_connected,
    .on_device_disconnected = platform_on_device_disconnected,
    .on_device_ready      = platform_on_device_ready,
    .on_controller_data   = platform_on_controller_data,
    .get_property         = platform_get_property,
    .on_oob_event         = platform_on_oob_event,
};

struct uni_platform* get_bt2maple_platform(void) {
    return &s_platform;
}

// ── The config button (GP22) while running ──────────────────────────────────────
// Tap (under 1 s): search for new controllers for 60 s, to pair one while another is connected (2 LED blinks).
// Hold for 3 s: forget all pairings (three long LED flashes). Held at power-on it opens the web config instead, as before.
// Runs in the service loop.
#define FORGET_HOLD_MS 3000
#define TAP_MAX_MS     1000
static void bt_service_config_button(async_context_t *ctx, uint32_t now) {
    static uint32_t down_since;
    static bool down, done;
    bool pressed = !gpio_get(PIN_MODE_BTN);             // pulled up in main(); pressed = low
    if (!pressed) {
        if (down && !done && now - down_since >= TAP_MAX_MS)
            maple_port_log_note("[bt] pairing button held %lu ms: under %d s, so nothing done (tap under 1 s, hold %d s)",
                                (unsigned long)(now - down_since), FORGET_HOLD_MS / 1000, FORGET_HOLD_MS / 1000);
        if (down && !done && now - down_since >= 30 && now - down_since < TAP_MAX_MS) {
            async_context_acquire_lock_blocking(ctx);
            s_pair_until_ms = (now + BT_PAIR_WINDOW_MS) | 1u;
            async_context_release_lock(ctx);
            maple_port_log_note("[bt] pairing button tapped: searching for new controllers for %d s", BT_PAIR_WINDOW_MS / 1000);
            led_blink(2);
        }
        down = done = false;
        return;
    }
    if (!down) { down = true; down_since = now; return; }
    if (done || now - down_since < FORGET_HOLD_MS) return;
    done = true;
    async_context_acquire_lock_blocking(ctx);
    uni_bt_del_keys_unsafe();
    async_context_release_lock(ctx);
    maple_port_log_note("[bt] pairing button held: all Bluetooth pairings forgotten");
    for (int i = 0; i < 3; i++) {                       // three long LED flashes to confirm
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0); sleep_ms(250);
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1); sleep_ms(250);
    }
}

// The Puru Puru Pack (maple core) -> every connected pad that can rumble. Repeats of a setting that is still running are
// skipped, so a game that refreshes it every frame does not flood the radio.
static uint32_t s_rumble_sends;                         // diagnostics: rumble commands sent to the pad
static void bt_service_rumble(async_context_t *ctx, uint32_t now) {
    static uint32_t seen_seq, until;
    static uint8_t last_strength;
    uint8_t strength; uint16_t ms;
    uint32_t seq = maple_port_rumble(&strength, &ms);
    if (seq == seen_seq) return;
    seen_seq = seq;
    bool running = last_strength && (int32_t)(until - now) > 40;
    if (strength && strength == last_strength && running && (int32_t)(now + ms - until) < 100) return;
    if (!strength && !last_strength) return;
    last_strength = strength;
    until = now + ms;
    async_context_acquire_lock_blocking(ctx);
    for (int i = 0; i < BT_MAX_PADS; i++) {
        uni_hid_device_t *d = (uni_hid_device_t *)s_pads[i];
        if (d && d->report_parser.play_dual_rumble && !rx_link_is_dreamwave(d, d->name))
            d->report_parser.play_dual_rumble(d, 0, strength ? ms : 0, strength, strength), s_rumble_sends++;
    }
    async_context_release_lock(ctx);
}

// Every 2 s: the longest gap between controller reports, into the Maple log when it is long enough to notice
static void bt_service_report_gaps(async_context_t *ctx, uint32_t now) {
    static uint32_t next, seen_conn, seen_ready, seen_disc, seen_msgs, seen_rumble;
    if ((int32_t)(now - next) < 0) return;
    next = now + 2000;
    async_context_acquire_lock_blocking(ctx);
    uint32_t gap = s_report_gap_max_ms;
    s_report_gap_max_ms = 0;
    uint32_t late = s_probe_late_max_ms;
    s_probe_late_max_ms = 0;
    bool scanning = uni_bt_is_scanning();
    uint32_t conn = s_ev_connected, ready = s_ev_ready, disc = s_ev_disconnected, msgs = rx_link_msgs_sent();
    bool link = rx_link_is_open();          // the lock is recursive
    int pads = 0, others = 0;
    for (int i = 0; i < BT_MAX_PADS; i++)
        if (s_pads[i]) { pads++; if (!rx_link_is_dreamwave(s_pads[i], s_pads[i]->name)) others++; }
    async_context_release_lock(ctx);
    if (conn != seen_conn || ready != seen_ready || disc != seen_disc)
        maple_port_log_note("[bt] events: %lu connected, %lu ready, %lu disconnected (now %d pads, %d not the mirror; mirror link %s)",
                            (unsigned long)(conn - seen_conn), (unsigned long)(ready - seen_ready),
                            (unsigned long)(disc - seen_disc), pads, others, link ? "open" : "closed");
    if (late >= 30)
        maple_port_log_note("[bt] Bluetooth processing held up for up to %lu ms", (unsigned long)late);
    if (gap >= 100)
        maple_port_log_note("[bt] longest gap between controller reports: %lu ms%s; %lu messages to the screen unit in 2 s",
                            (unsigned long)gap, scanning ? " (while searching for new controllers)" : "",
                            (unsigned long)(msgs - seen_msgs));
    static uint32_t seen_disc_n;
    if (s_disc_n != seen_disc_n) {
        async_context_acquire_lock_blocking(ctx);
        char nm[32]; memcpy(nm, s_disc_name, sizeof(nm)); uint16_t cod = s_disc_cod; uint8_t a[6]; memcpy(a, s_disc_addr, 6);
        uint32_t dn = s_disc_n;
        async_context_release_lock(ctx);
        maple_port_log_note("[bt] found %lu device(s) while searching; latest: %s, class %04X, %02X:%02X:%02X:%02X:%02X:%02X",
                            (unsigned long)(dn - seen_disc_n), nm, cod, a[0], a[1], a[2], a[3], a[4], a[5]);
        seen_disc_n = dn;
    }
    if (s_rumble_sends != seen_rumble)
        maple_port_log_note("[bt] rumble sent to the pad %lu times in 2 s", (unsigned long)(s_rumble_sends - seen_rumble));
    seen_rumble = s_rumble_sends;
    seen_conn = conn; seen_ready = ready; seen_disc = disc; seen_msgs = msgs;
}

// Writes the note about a gap in the reports, if there is a new one, into the log
static void bt_service_gap_notes(async_context_t *ctx) {
    static uint32_t seen;
    if (s_gap_note_seq == seen) return;
    async_context_acquire_lock_blocking(ctx);
    gap_note_t g = s_gap_note;
    seen = s_gap_note_seq;
    async_context_release_lock(ctx);
    maple_port_log_note("[bt] %lu ms: no reports for the previous %lu ms. Before: stick %d,%d -> Dreamcast %u,%u. After: stick %d,%d -> Dreamcast %u,%u",
                        (unsigned long)g.at_ms, (unsigned long)g.gap_ms, g.raw_x0, g.raw_y0, g.dc_x0, g.dc_y0, g.raw_x1, g.raw_y1, g.dc_x1, g.dc_y1);
}

// ── Everything printed (Bluepad32's and BTstack's own messages) also goes to the Maple log ─────────────────────────
// An extra stdio output collects the text in a ring (from any core or interrupt); the service loop moves whole lines into
// the log as "[sys] ...". Lines the log already has ([maple], [pad], [bt]) are skipped.
#define SYSLOG_RING 4096
static char s_sys_ring[SYSLOG_RING];
static uint32_t s_sys_head, s_sys_tail, s_sys_dropped;
static spin_lock_t *s_sys_lock;

// Called for everything that is printed, from any core or interrupt: into the ring, no waiting
static void syslog_out_chars(const char *buf, int len) {
    if (!s_sys_lock) return;
    uint32_t save = spin_lock_blocking(s_sys_lock);
    for (int i = 0; i < len; i++) {
        if (s_sys_head - s_sys_tail >= SYSLOG_RING) { s_sys_dropped++; break; }
        s_sys_ring[s_sys_head++ % SYSLOG_RING] = buf[i];
    }
    spin_unlock(s_sys_lock, save);
}
static stdio_driver_t s_sys_driver = { .out_chars = syslog_out_chars };

static void bt_syslog_init(void) {
    s_sys_lock = spin_lock_init((uint)spin_lock_claim_unused(true));
    stdio_set_driver_enabled(&s_sys_driver, true);
}

// Takes whole lines out of the ring and into the log
static void bt_service_syslog(void) {
    static char line[200];
    static size_t n;
    for (int budget = 0; budget < 2048; budget++) {
        uint32_t save = spin_lock_blocking(s_sys_lock);
        bool have = s_sys_tail != s_sys_head;
        char c = have ? s_sys_ring[s_sys_tail++ % SYSLOG_RING] : 0;
        spin_unlock(s_sys_lock, save);
        if (!have) break;
        if (c == '\r') continue;
        if (c != '\n' && n < sizeof(line) - 1) { line[n++] = c; continue; }
        if (c != '\n') continue;                       // over-long line: the rest is dropped up to its end
        line[n] = 0;
        // already in the log (our own lines, which are printed too), including the [sys] copies themselves
        bool ours = !strncmp(line, "[maple]", 7) || !strncmp(line, "[pad]", 5) || !strncmp(line, "[bt]", 4) ||
                    !strncmp(line, "[sys]", 5);
        if (n && !ours) maple_port_log_note("[sys] %s", line);
        n = 0;
    }
}

// ── Public API ────────────────────────────────────────────────────────────────

void bt_init(void) {
    bt_syslog_init();                                   // Bluepad32 / BTstack messages into the Maple log too
    printf("[bt] cyw43_arch_init starting\n");

    // Matches Bluepad32's official pico_w example exactly:
    // cyw43_arch_init() IS called by the app, not internally by uni_init().
    if (cyw43_arch_init()) {
        printf("[bt] cyw43_arch_init FAILED\n");
        // Hang — no LED available without CYW43
        while (1) tight_loop_contents();
    }

    // ── Stage 1: CYW43 up — 2 blinks ────────────────────────────────────────
    // If you see exactly 2 blinks, CYW43 hardware is working.
    printf("[bt] cyw43_arch_init OK — 2 blinks\n");
    led_blink(2);

    // ── Stage 2: Registering platform — 3 blinks ────────────────────────────
    printf("[bt] registering Bluepad32 platform\n");
    uni_platform_set_custom(get_bt2maple_platform());
    led_blink(3);

    // ── Stage 3: uni_init — LED off while BTstack initialises ───────────────
    // platform_on_init_complete() will turn LED solid + start scanning
    printf("[bt] calling uni_init\n");
    uni_init(0, NULL);

    // BTstack and Bluepad32 are driven by the CYW43 background interrupt on this core
    // (pico_cyw43_arch_lwip_threadsafe_background), which is all btstack_run_loop_execute() waits on. This loop takes its
    // place, so the thread context is free for slow work: SD card saves and the OLED. Bluetooth keeps running in the
    // interrupt while a save is in progress.
    printf("[bt] entering service loop (VMU storage, OLED)\n");
    async_context_t *ctx = cyw43_arch_async_context();
    while (true) {
        async_context_poll(ctx);                        // no-op for the background context
        vmu_storage_service();
        uint32_t now = to_ms_since_boot(get_absolute_time());
        bt_service_config_button(ctx, now);
        bt_service_scanning(ctx, now);
        bt_service_report_gaps(ctx, now);
        bt_service_rumble(ctx, now);
        bt_service_led(now);
        bt_service_gap_notes(ctx);
        bt_service_syslog();
        async_context_wait_for_work_ms(ctx, VMU_SERVICE_PERIOD_MS);
    }
}
