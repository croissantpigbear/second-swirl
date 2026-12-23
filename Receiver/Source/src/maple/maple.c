/**
 * maple.c: core 0. The console's questions come in and the answers go out through here.
 *
 *   core/maple_dev.c   the two wires: receives a frame, sends the reply
 *   core/mpd.c         what to answer, as a controller with a VMU and a rumble pack in it
 *   this file          connects those to the rest: the pad state, the saves, rumble, game IDs, and a log for finding problems
 *
 * The protocol core (core/mpd.c, host-tested) and the PIO responder
 * (core/maple_dev.c) come from Dreamwave. This file keeps the two functions main.c calls:
 * maple_init() and maple_run().
 *
 * Runs on the Maple core and never touches the SD card or the OLED.
 *
 * PIO: the Dreamwave RX and TX programs (maple_rx.pio, maple_tx.pio) need 24 + 30 instructions; one PIO block holds 32, so RX
 * runs in MAPLE_PIO (pio0) and TX in MAPLE_PIO_TX (pio1). The CYW43 driver, initialised later on core 1, takes a free block.
 * MapleSyrup's own maple.pio is no longer built: it loaded both programs into one block and did not mask the RX pins.
 */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "maple.h"
#include "vmu.h"
#include "vmu_port.h"
#include "config.h"
#include "controller.h"
#include "usb/usb_host.h"

#include "core/mpd.h"
#include "core/maple_dev.h"

#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "pico/flash.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifndef MAPLE_PIO_TX
#define MAPLE_PIO_TX     pio1
#endif
#ifndef MAPLE_SM_TX_PORT
#define MAPLE_SM_TX_PORT 0
#endif

/* controller.h: buttons (LE, active low), right trigger, left trigger, joy x/y, joy2 x/y: the GET_CONDITION layout */
_Static_assert(sizeof(dc_controller_state_t) == 8, "dc_controller_state_t layout changed: update pad_from_state()");
_Static_assert(offsetof(dc_controller_state_t, right_trigger) == 2 && offsetof(dc_controller_state_t, joy2_y) == 7,
               "dc_controller_state_t layout changed: update pad_from_state()");

static mpd_t       s_mpd;
static maple_dev_t s_maple;

/* The shared controller state in the protocol core's terms */
static mpd_pad_t pad_from_state(const dc_controller_state_t *st)
{
    mpd_pad_t p;
    p.buttons = (uint16_t)(st->buttons | 0xF000u);      /* bits 12-15 have no button: report them released, as a pad does */
    p.trig_r  = st->right_trigger;
    p.trig_l  = st->left_trigger;
    p.joy_x   = st->joy_x;
    p.joy_y   = st->joy_y;
    p.joy_x2  = st->joy2_x;
    p.joy_y2  = st->joy2_y;
    return p;
}

/* ---- callbacks from the protocol core: all tiny, none blocks, none touches the card ---- */

/* What the console is actually sent, each time it changes (buttons, triggers, stick), for the Maple log: a ring written
 * here on the Maple core, read by maple_port_log_misses() on the service loop. */
#define PAD_LOG 64
static struct { uint32_t ms; mpd_pad_t pad; } s_pad_log[PAD_LOG];
static volatile uint32_t s_pad_log_n;
static mpd_pad_t s_pad_last;
static bool s_pad_log_on;

void maple_port_set_pad_log(bool on)
{
    s_pad_log_on = on;
}

/* The console asks for the controller: give it the newest state */
static void cb_get_pad(void *ctx, mpd_pad_t *out)
{
    (void)ctx;
    dc_controller_state_t st;
    controller_state_read(&st);
    *out = pad_from_state(&st);
    if (memcmp(out, &s_pad_last, sizeof(*out)) != 0)
    {
        uint32_t n = s_pad_log_n;
        s_pad_log[n % PAD_LOG].ms = time_us_32() / 1000u;
        s_pad_log[n % PAD_LOG].pad = *out;
        __atomic_store_n(&s_pad_log_n, n + 1, __ATOMIC_RELEASE);
        s_pad_last = *out;
    }
}

static void cb_commit_begin(void *ctx, uint16_t block) { (void)ctx; (void)block; vmu_port_commit_begin(); }
static void cb_commit(void *ctx, uint16_t block)        { (void)ctx; (void)block; vmu_port_commit_end(); }
/* Puru Puru Pack -> the Bluetooth pad: the latest setting, picked up by bt.c's service loop (maple_port_rumble). */
static volatile uint32_t s_rumble_seq;
static volatile uint32_t s_rumble_value;              /* strength | ms << 8, one word so it is read whole */
static void cb_vibrate(void *ctx, uint8_t strength, uint16_t ms)
{
    (void)ctx;
    s_rumble_value = (uint32_t)strength | ((uint32_t)ms << 8);
    __atomic_fetch_add(&s_rumble_seq, 1u, __ATOMIC_RELEASE);
}

uint32_t maple_port_rumble(uint8_t *strength, uint16_t *ms)
{
    uint32_t seq = __atomic_load_n(&s_rumble_seq, __ATOMIC_ACQUIRE);
    uint32_t v = s_rumble_value;
    *strength = (uint8_t)v;
    *ms = (uint16_t)(v >> 8);
    return seq;
}

static void cb_lcd(void *ctx, const uint8_t *bitmap)    { (void)ctx; vmu_port_lcd_write(bitmap); }

/*
 * The OpenMenu/GDEMU GameID command. Accepted at either the VMU or the main-peripheral address (the original assumed the VMU;
 * which one OpenMenu uses has not been verified). The hash is taken over the bytes as they arrive on the wire (each 4-byte
 * word reversed), exactly as the original firmware did, so existing per-game configuration keys keep matching.
 */
/*
 * GameID (command 0x21 = 33). openMenu's vm2_set_id() sends, as the console's memory sees it:
 *   bytes 0..3    the memory card function code (00 00 00 02)
 *   bytes 4..15   the product ID, e.g. "T-8101N", NUL-padded (strncpy)            <- 4 words when no name is sent
 *   bytes 16..143 the game's name, NUL-padded                                      <- 36 words with the name
 * at boot it sends the ID "openmenu", so the menu gets its own banks too. The banks are keyed on the product ID alone, so the
 * same game always lands in the same banks whatever name openMenu has for it; the name only labels the game's folder on the
 * card. Anything else is keyed on the whole payload, as before.
 */
#define GAMEID_FUNC_MEMCARD 0x00000002u

/* The product ID from an openMenu GameID message, or 0 if it isn't one */
static size_t openmenu_product_id(const uint8_t *img, uint8_t words, uint8_t out[12])
{
    if (words < 4)
        return 0;
    uint32_t func = ((uint32_t)img[0] << 24) | ((uint32_t)img[1] << 16) | ((uint32_t)img[2] << 8) | img[3];
    if (func != GAMEID_FUNC_MEMCARD)
        return 0;
    size_t n = 0;
    while (n < 12 && img[4 + n] != 0)
        n++;
    while (n > 0 && img[4 + n - 1] == ' ')          /* trailing spaces are padding, not part of the ID */
        n--;
    memcpy(out, img + 4, n);
    return n;
}

/* A command the protocol core doesn't know. Only GameID is ours: note which game is starting. */
static bool cb_vendor(void *ctx, uint8_t slot, uint8_t cmd, const uint8_t *payload_image, uint8_t words)
{
    (void)ctx; (void)slot;
    if (cmd != MAPLE_CMD_GAME_ID)
        return false;

    uint8_t id[12];
    size_t idn = openmenu_product_id(payload_image, words, id);
    if (idn > 0)
    {
        /* the title, when sent: bytes 16..143, NUL-padded; trailing spaces trimmed. It only names the game's folder */
        size_t tn = 0;
        const char *title = (const char *)payload_image + 16;
        if (words >= 36)
        {
            while (tn < 128 && title[tn] != 0)
                tn++;
            while (tn > 0 && title[tn - 1] == ' ')
                tn--;
        }
        vmu_port_note_game(id, idn, title, tn);
        return true;
    }

    uint8_t wire[VMU_STORE_GAMEID_MAX];             /* another sender: the whole payload, in wire byte order as before */
    size_t n = (size_t)words * 4;
    if (n > sizeof(wire))
        n = sizeof(wire);
    for (size_t i = 0; i < n; i += 4)               /* n is a multiple of 4 */
        for (size_t j = 0; j < 4; j++)
            wire[i + j] = payload_image[i + 3 - j];
    vmu_port_note_game_id(wire, n);
    return true;
}

/* ---------------------------------------------------------------- re-plugging the VMU and the rumble pack
 *
 * Windows CE games (Resident Evil 2 and others) give up on a VMU or a Puru Puru Pack for good when one frame to it goes
 * unanswered, and they only look for one again when the controller reports it newly inserted. The controller keeps
 * playing, so the game simply stops seeing the VMU and the pack. A frame can be lost when the bus is disturbed, or when
 * core 1 pauses this core to write Bluetooth pairings to flash. So when the Maple core sees a frame lost (a bus error,
 * or several polls in a row missed while the console was talking to us), it reports both as unplugged for a few polls
 * and then as inserted again, exactly what pulling a VMU out and pushing it back in does. The game finds them again.
 * SELECT + R2 on the pad does the same by hand. */
#define REPLUG_POLLS        20u     /* polls the console sees them unplugged (about 1/3 s) */
#define REPLUG_GAP_MIN_MS   70u     /* the console polls every 17-20 ms: this long without a frame lost at least 2 */
#define REPLUG_GAP_MAX_MS   2000u   /* longer: the console was off or resetting, and looks for everything again anyway */
#define REPLUG_SPACING_MS   3000u
#define REPLUG_AUTO_MAX     3u      /* automatic re-plugs per minute; more and they stop until the console goes quiet */
#define REPLUG_STEADY       30u     /* only after this many polls in a row arrived on time (half a second of play) */
#define REPLUG_ON_TIME_MS   40u

enum { REPLUG_NONE, REPLUG_BUS_ERROR, REPLUG_GAP, REPLUG_BY_HAND };

static uint32_t s_rp_frames, s_rp_errors, s_rp_last_frame_ms, s_rp_last_ms, s_rp_window_ms, s_rp_in_window, s_rp_steady;
static bool     s_rp_suspended;
static volatile uint32_t s_rp_count, s_rp_gap_ms;     /* written by the Maple core, logged by the service loop */
static volatile uint8_t  s_rp_reason;
static volatile bool     s_rp_by_hand;

/* All the ways a frame can be lost, added up */
static uint32_t bus_errors(void)
{
    const maple_dev_stats_t *ds = &s_maple.stats;
    return ds->bad_start + ds->rx_timeouts + ds->rx_overruns + ds->rx_overflows + ds->bus_stuck + ds->tx_stall_timeouts +
           s_mpd.stats.crc_errors + s_mpd.stats.framing_errors;
}

void maple_port_replug(void)
{
    s_rp_by_hand = true;                            /* picked up by the Maple core on its next frame */
}

/* Maple core, after each step */
static void replug_check(void)
{
    uint32_t now = to_ms_since_boot(get_absolute_time());
    uint32_t frames = s_maple.stats.frames_rx, errors = bus_errors();
    /* playing: the console has been polling us steadily, as it does all the time once a game runs */
    bool talking = s_rp_steady >= REPLUG_STEADY && now - s_rp_last_frame_ms < REPLUG_GAP_MAX_MS;
    uint8_t reason = REPLUG_NONE;
    uint32_t gap = 0;

    if (errors != s_rp_errors)
    {
        if (talking)
            reason = REPLUG_BUS_ERROR;
        s_rp_errors = errors;
    }
    if (frames != s_rp_frames)
    {
        if (s_rp_last_frame_ms != 0)
        {
            gap = now - s_rp_last_frame_ms;
            if (gap >= REPLUG_GAP_MIN_MS && gap < REPLUG_GAP_MAX_MS && talking && reason == REPLUG_NONE)
                reason = REPLUG_GAP;
            if (gap >= REPLUG_GAP_MAX_MS)
            {
                s_rp_suspended = false;             /* the console was quiet: a new start, automatic re-plugs allowed again */
                s_rp_window_ms = 0;
            }
            if (gap < REPLUG_ON_TIME_MS)
                s_rp_steady++;
            else
                s_rp_steady = 0;
        }
        s_rp_frames = frames;
        s_rp_last_frame_ms = now | 1u;
    }

    if (s_rp_by_hand)
    {
        s_rp_by_hand = false;
        reason = REPLUG_BY_HAND;
    }
    else if (reason != REPLUG_NONE)
    {
        if (s_rp_suspended || s_mpd.subs_hidden || (s_rp_last_ms != 0 && now - s_rp_last_ms < REPLUG_SPACING_MS))
            return;
        if (s_rp_window_ms == 0 || now - s_rp_window_ms >= 60000u)
        {
            s_rp_window_ms = now | 1u;
            s_rp_in_window = 0;
        }
        if (++s_rp_in_window > REPLUG_AUTO_MAX)
        {
            s_rp_suspended = true;                  /* something keeps disturbing the bus: don't keep pulling the VMU out */
            return;
        }
    }
    else
        return;

    mpd_replug_subs(&s_mpd, REPLUG_POLLS);
    s_rp_last_ms = now | 1u;
    s_rp_gap_ms = gap;
    s_rp_reason = reason;
    __atomic_fetch_add(&s_rp_count, 1u, __ATOMIC_RELEASE);
}

/* ---------------------------------------------------------------- public API */

/* diagnostics log state (below); reset by maple_init() */
static size_t   s_log_len;
static uint32_t s_miss_seen, s_traced;

void maple_init(void)
{
    /* Let the Bluetooth core pause this one while it writes flash (Bluetooth pairing keys). Without this every such write
     * is refused ("not permitted") and silently skipped, so pairings were never saved or forgotten, and a key left in
     * flash by other firmware could never be replaced: a pad put back into pairing mode was then refused forever. The
     * pause is handled in RAM; the Maple bus misses a few polls while a key is written, which only happens on pairing. */
    flash_safe_execute_core_init();

    vmu_init();

    mpd_callbacks_t cb = {
        .lcd_write = cb_lcd,
        .commit_begin = cb_commit_begin,
        .block_committed = cb_commit,
        .get_pad = cb_get_pad,
        .vendor_cmd = cb_vendor,
        .vibrate = cb_vibrate,
        .ctx = NULL,
    };
    mpd_init(&s_mpd, vmu_port_live_image(), &cb);
    mpd_set_rumble_present(&s_mpd, true);           /* a Puru Puru Pack in slot 2: its vibration goes to the pad */
    s_miss_seen = s_traced = 0;
    s_rp_frames = s_rp_errors = s_rp_last_frame_ms = s_rp_last_ms = s_rp_window_ms = s_rp_in_window = s_rp_steady = 0;
    s_rp_suspended = false;
    s_rp_by_hand = false;
    s_pad_log_n = 0;
    s_pad_log_on = false;
    memset(&s_pad_last, 0, sizeof(s_pad_last));
    s_log_len = 0;

    maple_dev_config_t cfg;
    maple_dev_config_default(&cfg);
    cfg.pin_base = PIN_MAPLE_SDCKA;                 /* SDCKB must be the next GPIO, as it is in the original */
    cfg.rx_pio = MAPLE_PIO;     cfg.rx_sm = MAPLE_SM_RX;
    cfg.tx_pio = MAPLE_PIO_TX;  cfg.tx_sm = MAPLE_SM_TX_PORT;
#ifdef MAPLE_REPLY_IDLE_US
    cfg.neutral_us = MAPLE_REPLY_IDLE_US;           /* how long the bus must be idle before we answer (default 50 us) */
#endif
    maple_dev_init(&s_maple, &s_mpd, &cfg);

    printf("[maple] init: SDCKA=GP%u SDCKB=GP%u (receiver core)\n", PIN_MAPLE_SDCKA, PIN_MAPLE_SDCKB);
}

/* One receive / handle / reply cycle plus the image swap. Exposed (not in maple.h) so the host tests can drive it. */
bool maple_port_step(void);
bool maple_port_step(void)
{
    bool replied = maple_dev_step(&s_maple);
    replug_check();

    /* Between frames, and never part-way through a block write, adopt a freshly loaded bank if one is waiting */
    uint8_t *img = vmu_port_poll_swap(mpd_write_in_progress(&s_mpd));
    if (img)
        s_mpd.vmu = img;
    return replied;
}

/* ---------------------------------------------------------------- diagnostics log (service loop only) */

/* Each line goes to the serial log and into a buffer that vmu.c appends to MAPLE_LOG_FILE on the SD card. */
static char     s_log[6144];
static uint32_t s_log_dropped;

static void log_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void log_line(const char *fmt, ...)
{
    char l[360];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(l, sizeof(l) - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if ((size_t)n > sizeof(l) - 2)
        n = (int)sizeof(l) - 2;
    printf("%s\n", l);
    l[n++] = '\n';
    if (s_log_len + (size_t)n <= sizeof(s_log))
    {
        memcpy(s_log + s_log_len, l, (size_t)n);
        s_log_len += (size_t)n;
    }
    else
        s_log_dropped++;
}

void maple_port_log_note(const char *fmt, ...)
{
    char l[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(l, sizeof(l), fmt, ap);
    va_end(ap);
    log_line("%s", l);
}

const char *maple_port_log_text(size_t *len)
{
    if (s_log_dropped && s_log_len + 48 <= sizeof(s_log))
    {
        s_log_len += (size_t)snprintf(s_log + s_log_len, sizeof(s_log) - s_log_len, "[maple] (%lu lines lost)\n",
                                      (unsigned long)s_log_dropped);
        s_log_dropped = 0;
    }
    *len = s_log_len;
    return s_log;
}

void maple_port_log_consumed(void)
{
    s_log_len = 0;
}

static const char *cmd_name(unsigned c);

/* Log, as they happen, the frames the console sent (apart from the controller polls) and what we answered, plus any
 * command answered "unknown" or "not supported". Windows CE games ask for more than most; this shows what. */
void maple_port_log_misses(void)
{
    static uint32_t replugs_logged;
    uint32_t rp = __atomic_load_n(&s_rp_count, __ATOMIC_ACQUIRE);
    if (rp != replugs_logged)
    {
        uint8_t why = s_rp_reason;
        if (why == REPLUG_GAP)
            log_line("[maple] no frame for %lu ms (polls missed): VMU and rumble pack unplugged and plugged back in",
                     (unsigned long)s_rp_gap_ms);
        else
            log_line("[maple] %s: VMU and rumble pack unplugged and plugged back in",
                     why == REPLUG_BY_HAND ? "SELECT + R2" : "bus error (a frame was lost)");
        if (s_rp_suspended)
            log_line("[maple] too many lost frames: automatic re-plugging paused until the console goes quiet");
        replugs_logged = rp;
    }

    uint32_t seen = s_miss_seen, traced = s_traced;
    uint8_t slot, cmd, words; uint32_t func;
    while (seen < s_mpd.miss_count)
    {
        if (mpd_miss_get(&s_mpd, seen, &slot, &cmd, &words, &func))
            log_line("[maple] not answered: %s command %u, function %08lX, %u words",
                     slot == 0x20 ? "controller" : "VMU", cmd, (unsigned long)func, words);
        seen++;
    }

    uint32_t count = s_mpd.trace_count;
    if (count - traced > MPD_TRACE_LOG)
    {
        log_line("[maple] (%lu frames not shown)", (unsigned long)(count - traced - MPD_TRACE_LOG));
        traced = count - MPD_TRACE_LOG;
    }
    uint8_t dst, reply; uint32_t w0, w1;
    for (; traced < count; traced++)
        if (mpd_trace_get(&s_mpd, traced, &dst, &cmd, &words, &reply, &w0, &w1))
            log_line("[maple] frame to %02X: %s(%u) %u words [%08lX %08lX] -> %u",
                     dst, cmd_name(cmd < 15 ? cmd : 15), cmd, words, (unsigned long)w0, (unsigned long)w1, reply);
    s_miss_seen = seen;
    s_traced = traced;

    /* every change in what the console is sent: time, buttons (pressed = 0 bits), triggers, stick. Many lines while
     * playing, so only when asked for (maple_port_set_pad_log: a maple_pad.on file on the card) */
    static uint32_t pads_seen;
    uint32_t pn = __atomic_load_n(&s_pad_log_n, __ATOMIC_ACQUIRE);
    if (pn < pads_seen || !s_pad_log_on)
        pads_seen = pn;
    if (pn - pads_seen > PAD_LOG)
    {
        log_line("[pad] (%lu changes not shown)", (unsigned long)(pn - pads_seen - PAD_LOG));
        pads_seen = pn - PAD_LOG;
    }
    for (; pads_seen < pn; pads_seen++)
    {
        unsigned i = pads_seen % PAD_LOG;
        const mpd_pad_t *p = &s_pad_log[i].pad;
        log_line("[pad] %lu ms: buttons %04X  L %u R %u  stick %u,%u  stick2 %u,%u", (unsigned long)s_pad_log[i].ms,
                 p->buttons, p->trig_l, p->trig_r, p->joy_x, p->joy_y, p->joy_x2, p->joy_y2);
    }
}

/* Every 2 s while the console is talking, print what it asked for and any bus trouble since the last line, e.g.
 *   [maple] 2s: pad info:1 all:1 cond:120 | vmu info:1 all:1 meminfo:1 read:5 | rx ok:128 bad-start:0 timeout:0 ...
 * so a game that never gets as far as using the VMU shows where it stops. Service loop. */
static const char *cmd_name(unsigned c)
{
    static const char *const k[16] = { "0", "info", "all", "reset", "kill", "5", "6", "7", "8", "cond", "meminfo",
                                       "read", "write", "lasterr", "setcond", "other" };
    return k[c & 15];
}

static unsigned long since(uint32_t now, uint32_t before)   /* counters restart if the core is re-initialised */
{
    return (unsigned long)(now >= before ? now - before : now);
}

uint32_t maple_port_frames_rx(void)
{
    return s_maple.stats.frames_rx;
}

void maple_port_log_activity(uint32_t now_ms)
{
    static uint32_t last_ms, prev_cmd[2][16];
    static maple_dev_stats_t prev_dev;
    static mpd_stats_t prev_mpd;
    if ((uint32_t)(now_ms - last_ms) < 2000u)
        return;
    last_ms = now_ms;

    const maple_dev_stats_t ds = s_maple.stats;
    const mpd_stats_t ms = s_mpd.stats;
    if (ds.frames_rx == prev_dev.frames_rx && ds.bad_start == prev_dev.bad_start && ds.rx_timeouts == prev_dev.rx_timeouts)
        return;                                     /* the console is quiet (or off): nothing to say */

    char line[320];
    int n = snprintf(line, sizeof(line), "[maple] 2s:");
    for (unsigned slot = 0; slot < 2; slot++)
    {
        n += snprintf(line + n, sizeof(line) - (size_t)n, "%s", slot ? " | vmu" : " pad");
        for (unsigned c = 0; c < 16 && n < (int)sizeof(line) - 24; c++)
        {
            uint32_t v = s_mpd.cmd_seen[slot][c];
            if (since(v, prev_cmd[slot][c]) != 0)
                n += snprintf(line + n, sizeof(line) - (size_t)n, " %s:%lu", cmd_name(c), since(v, prev_cmd[slot][c]));
            prev_cmd[slot][c] = v;
        }
    }
    if (n < (int)sizeof(line) - 1)
        snprintf(line + n, sizeof(line) - (size_t)n,
                 " | rx ok:%lu bad-start:%lu timeout:%lu overrun:%lu crc:%lu framing:%lu other-addr:%lu (last %02X cmd %u)"
                 " stuck:%lu work-max:%luus slowest-reply:%luus",
                 since(ds.frames_rx, prev_dev.frames_rx), since(ds.bad_start, prev_dev.bad_start),
                 since(ds.rx_timeouts, prev_dev.rx_timeouts),
                 since(ds.rx_overruns + ds.rx_overflows, prev_dev.rx_overruns + prev_dev.rx_overflows),
                 since(ms.crc_errors, prev_mpd.crc_errors), since(ms.framing_errors, prev_mpd.framing_errors),
                 since(ms.frames_ignored, prev_mpd.frames_ignored), s_mpd.ignored_last_dst, s_mpd.ignored_last_cmd,
                 since(ds.bus_stuck + ds.tx_stall_timeouts, prev_dev.bus_stuck + prev_dev.tx_stall_timeouts),
                 (unsigned long)ds.handler_us_max, (unsigned long)ds.turnaround_us_max);
    log_line("%s", line);
    s_maple.stats.turnaround_us_max = 0;            /* per line: the slowest answer in these 2 s */
    s_maple.stats.handler_us_max = 0;
    prev_dev = ds;
    prev_mpd = ms;
}

void __attribute__((noreturn)) __time_critical_func(maple_run)(void)
{
    printf("[maple] run loop started\n");
    vmu_port_set_maple_running(true);
    while (true)
    {
        usb_host_task();                            /* once per frame, as before */
        maple_port_step();
    }
}
