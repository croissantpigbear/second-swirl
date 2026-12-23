/**
 * vmu.c: ties the VMU together: storage (vmu_store.c), the SD card, the picture the console draws on the VMU, the screen and
 * the link to the mirror. vmu_storage_service() at the bottom is core 1's regular round.
 *
 * Keeps the public functions that MapleSyrup's version had (vmu_init, vmu_sd_attach, vmu_set_bank, vmu_get_bank,
 * vmu_get_lcd, vmu_lcd_dirty, vmu_on_game_id), but the Maple command handling is gone (see core/mpd.c) and everything that
 * touches the SD card now runs on the Bluetooth core through vmu_store.c.
 *
 * Needs from the project: vmu.h (VMU_IMAGE_SIZE, VMU_NUM_BANKS, VMU_LCD_BYTES), storage/sd_card.h, storage/sd_paths.h and
 * storage/vmu_file.h (the card),
 * config_store.h (game_cfg_t, config_game_by_hash, g_current_game_hash), display/rx_screen.h (the OLED status screen).
 */

#include "vmu.h"
#include "vmu_port.h"
#include "vmu_store.h"
#include "storage/sd_card.h"
#include "storage/sd_paths.h"
#include "storage/vmu_file.h"
#include "storage/games.h"
#include "vmu_names.h"
#include "vmu_format.h"
#include "config_store.h"
#include "display/rx_screen.h"
#include "display/rx_tft.h"
#include "link/rx_link.h"

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

_Static_assert(VMU_IMAGE_SIZE == VMU_STORE_IMAGE_SIZE, "VMU image size differs from vmu_store");
_Static_assert(VMU_NUM_BANKS == VMU_STORE_BANKS, "bank count differs from vmu_store");
_Static_assert((int)VMU_FILE_OK == VMU_STORE_LOAD_OK && (int)VMU_FILE_FAILED == VMU_STORE_LOAD_FAILED && VMU_FILE_SIZE == VMU_IMAGE_SIZE,
               "vmu_file and vmu_store must agree");
_Static_assert(VMU_LCD_BYTES == 192, "the LCD is 48x32 at 1 bpp = 192 bytes");

static uint8_t     g_buf_a[VMU_IMAGE_SIZE];
static uint8_t     g_buf_b[VMU_IMAGE_SIZE];
static vmu_store_t g_store;

/* LCD image: written by the Maple core, shown by the Bluetooth core. A seqlock gives the display a consistent copy. */
static uint8_t           g_lcd_buf[VMU_LCD_BYTES];
static volatile uint32_t g_lcd_seq;
static volatile uint32_t g_lcd_dirty;
static uint8_t           g_lcd_shown[VMU_LCD_BYTES];   /* core 1's copy, drawn on the OLED */
static bool              g_lcd_have;                   /* false until the console sends its first image */
#define BANK_STEP_HOLD_MS 3000
static volatile int32_t  g_step_target = -1;            /* see vmu_port_step_base() */
static volatile uint32_t g_step_ms;

/* ---- storage backend: the project's SD functions, the project's configuration ---- */
static int be_load(uint8_t *image, const char *filename) { return (int)vmu_file_load(image, filename); }
/* A game's folder is created only when it first saves, so visiting a game leaves nothing behind on the card */
static bool be_save(const uint8_t *image, const char *filename)
{
    const char *slash = strrchr(filename, '/');
    if (slash)
    {
        char dir[VMU_STORE_NAME_MAX];
        size_t n = (size_t)(slash - filename);
        if (n >= sizeof(dir))
            return false;
        memcpy(dir, filename, n);
        dir[n] = '\0';
        if (!sd_mkdirs(dir))
            return false;
    }
    return vmu_file_save(image, filename);
}

/* For sd_find_dir(): does this folder belong to the game with that ID? */
static bool match_game_id(const char *entry, const void *id) { return vmu_names_matches_id(entry, (const char *)id); }

volatile uint8_t g_game_stick_fix;
static volatile uint8_t  g_notice;                  /* RX_NOTICE_*, shown for a moment */
static volatile uint32_t g_notice_ms;
#define NOTICE_MS 2500
static uint32_t g_recent_hash;                      /* a game still to be noted in the card's list (games.h), 0 = none */
static char     g_recent_name[GAMES_NAME_MAX];
static char     g_title_pending[GAMES_NAME_MAX];    /* its name (be_game_dir), taken with the game (be_game_changed) */
static uint8_t g_stick_fix_pending;                 /* from the title (be_game_dir), applied with the game (be_game_changed) */

/* The folder for a game openMenu identified: an existing one with this product ID if there is one (whatever its title now),
 * otherwise "VMU/<title> (<ID>)". Saves made with the earlier hash-named files ("<8 hex>.V<n>" in the root) are moved in. */
static void be_game_dir(uint32_t hash, const char *id, const char *title, char *dir, size_t n)
{
    if (hash != g_current_game_hash)                /* (it is also called again for the same game, when a card is put in) */
    {
        g_stick_fix_pending = game_stick_fix_title(title) ? GAME_STICK_FIX_SONIC_DZ : 0;
        snprintf(g_title_pending, sizeof(g_title_pending), "%.*s", GAMES_NAME_MAX - 1, title[0] ? title : id);
    }
    char found[VMU_STORE_DIR_MAX];
    if (sd_find_dir(VMU_NAMES_ROOT, match_game_id, id, found, sizeof(found)))
        snprintf(dir, n, "%s/%s", VMU_NAMES_ROOT, found);
    else
        vmu_names_game_dir(id, title, dir, n);

    for (unsigned b = 0; b < VMU_NUM_BANKS; b++)
    {
        char old[VMU_STORE_NAME_MAX], now[VMU_STORE_NAME_MAX];
        vmu_store_filename(hash, (uint8_t)b, old, sizeof(old));
        if (!sd_file_exists(old))
            continue;
        vmu_names_bank_file(dir, b, now, sizeof(now));
        if (!sd_file_exists(now) && sd_mkdirs(dir) && sd_rename(old, now))
            printf("[vmu] moved %s -> %s\n", old, now);
    }
    printf("[vmu] %s -> %s\n", id, dir);
}
static int be_exists(const char *filename) { return (int)vmu_file_exists(filename); }
static uint32_t be_now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

static int be_game_default_bank(uint32_t hash)
{
    game_cfg_t *gc = config_game_by_hash(hash);
    return (gc && gc->vmu_bank != 0xFF) ? (int)gc->vmu_bank : -1;
}


/* "sonic adventure" anywhere in the title, whatever the capitals */
bool game_stick_fix_title(const char *title)
{
    static const char want[] = "sonic adventure";
    if (!title)
        return false;
    for (const char *p = title; *p; p++)
    {
        size_t i = 0;
        while (want[i] && p[i] && (p[i] | 0x20) == want[i])
            i++;
        if (!want[i])
            return true;
    }
    return false;
}

/* A different game has started: its button settings and stick fix apply from now on */
static void be_game_changed(uint32_t hash)
{
    const game_cfg_t *gc = config_game_by_hash(hash);
    uint8_t choice = gc ? gc->stick_fix : STICK_FIX_AUTO;           /* the settings page's, else by title */
    g_game_stick_fix = choice == STICK_FIX_OFF ? 0 : choice == STICK_FIX_ON ? GAME_STICK_FIX_SONIC_DZ : g_stick_fix_pending;
    g_stick_fix_pending = 0;
    g_recent_hash = hash;
    memcpy(g_recent_name, g_title_pending, sizeof(g_recent_name));
    g_title_pending[0] = '\0';
    if (g_game_stick_fix)
        printf("[vmu] stick fix on for this game (dead zone %u)\n", g_game_stick_fix);
    const game_cfg_t *was = config_game_by_hash(g_current_game_hash);
    if (was && was->ctrl_mode != 0xFF)      /* the last game had a mode of its own: don't leave this one in it */
        controller_set_mode((ctrl_mode_t)config_global()->default_ctrl_mode);
    g_current_game_hash = hash;         /* hid_map.c uses this to pick per-game button configuration */
    printf("[vmu] game %08lX\n", (unsigned long)hash);
}

void vmu_port_set_stick_fix(bool on)
{
    g_game_stick_fix = on ? GAME_STICK_FIX_SONIC_DZ : 0;
    g_notice_ms = be_now_ms();
    g_notice = on ? RX_NOTICE_FIX_ON : RX_NOTICE_FIX_OFF;
}

/* ---------------------------------------------------------------- which banks hold saves (for the screens)
 * The live bank is looked at in memory every round. The others are read from the card once, one per round, when the game or
 * the card changes; a bank we leave keeps what was last seen in it. */
static uint16_t g_used;                             /* bit n: bank n holds a save */
static unsigned g_used_next;                        /* the next bank to read; VMU_NUM_BANKS = done */
static uint32_t g_used_game;

static void banks_used_restart(void) { g_used_next = 0; }

static void banks_used_step(vmu_store_status_t *st)
{
    if (st->game_hash != g_used_game)
    {
        g_used_game = st->game_hash;
        banks_used_restart();
    }
    if (g_used_next == 0)
        g_used = 0;
    if (st->sd_available && !st->busy && g_used_next < VMU_NUM_BANKS)
    {
        unsigned b = g_used_next++;
        if (b != st->bank)
        {
            char path[VMU_STORE_NAME_MAX];
            vmu_store_path(vmu_store_game_dir(&g_store), st->game_hash, (uint8_t)b, path, sizeof(path));
            if (vmu_file_has_saves(path) != 0)
                g_used |= (uint16_t)(1u << b);      /* (one that can't be read is better not called empty) */
        }
    }
    uint16_t live = (uint16_t)(1u << st->bank);
    if (st->sd_error || vmu_has_saves(vmu_store_live(&g_store))) g_used |= live;
    else                                                         g_used &= (uint16_t)~live;
    st->banks_used = g_used;
    st->banks_known = st->sd_available && g_used_next >= VMU_NUM_BANKS;
}

/* ---------------------------------------------------------------- the project's existing API */

/* SD diagnostics log state (log_to_card below) */
static int8_t   g_log_enabled = -1;                 /* -1: not checked yet (the card is looked at once per power-on) */
static bool     g_log_started;
static uint32_t g_log_written;

void vmu_init(void)
{
    static const vmu_store_backend_t be = { be_load, be_save, be_now_ms, be_game_default_bank, be_game_changed, be_game_dir, be_exists };
    vmu_store_init(&g_store, &be, NULL, g_buf_a, g_buf_b);
    memset(g_lcd_buf, 0, sizeof(g_lcd_buf));
    g_log_enabled = -1;
    g_log_started = false;
    g_log_written = 0;
    g_lcd_seq = 0;
    g_lcd_dirty = 0;
    g_lcd_have = false;
    g_step_target = -1;
    g_game_stick_fix = 0;
    g_stick_fix_pending = 0;
    g_notice = 0;
    g_recent_hash = 0;
    g_title_pending[0] = '\0';
    g_used_game = 0;
    banks_used_restart();
    printf("[vmu] init: 2 x %u KB images, bank 0\n", VMU_IMAGE_SIZE / 1024);
}

void vmu_sd_attach(bool available)
{
    vmu_store_attach_sd(&g_store, available);
}

/* The last bank asked for, so quick presses of "next"/"previous" step on from it rather than from a bank that is still
 * being left (a switch takes a card read). Forgotten once it is live, or after BANK_STEP_HOLD_MS. */

void vmu_set_bank(uint8_t bank)
{
    g_step_ms = be_now_ms();
    g_step_target = bank;
    vmu_store_request_bank(&g_store, bank);         /* never blocks: the Bluetooth core does the work */
}

uint8_t vmu_port_step_base(void)
{
    uint8_t live = vmu_get_bank();
    int32_t t = g_step_target;
    if (t >= 0 && t != live && (uint32_t)(be_now_ms() - g_step_ms) < BANK_STEP_HOLD_MS)
        return (uint8_t)t;
    return live;
}

uint8_t vmu_get_bank(void)
{
    return vmu_store_status(&g_store).bank;
}

const uint8_t *vmu_get_lcd(void) { return g_lcd_buf; }

bool vmu_lcd_dirty(void)
{
    return __atomic_exchange_n(&g_lcd_dirty, 0u, __ATOMIC_ACQ_REL) != 0;
}

void vmu_on_game_id(const uint8_t *game_id, uint8_t len)
{
    vmu_store_note_game_id(&g_store, game_id, len);
}

/* No longer used: the Maple command handling moved to core/mpd.c. Kept so anything still referencing it links. */
uint32_t vmu_handle_command(uint8_t cmd, uint8_t dest, uint8_t src, const uint32_t *raw_req, uint8_t req_words, uint8_t *out)
{
    (void)cmd; (void)dest; (void)src; (void)raw_req; (void)req_words; (void)out;
    return 0;
}

/* ---------------------------------------------------------------- port interface */

uint8_t *vmu_port_live_image(void) { return vmu_store_live(&g_store); }
void vmu_port_commit_begin(void)   { vmu_store_commit_begin(&g_store); }
void vmu_port_commit_end(void)     { vmu_store_commit_end(&g_store); }
void vmu_port_note_game_id(const uint8_t *b, size_t n) { vmu_store_note_game_id(&g_store, b, n); }
void vmu_port_note_game(const uint8_t *id, size_t idn, const char *title, size_t tn) { vmu_store_note_game(&g_store, id, idn, title, tn); }
uint8_t *vmu_port_poll_swap(bool writing) { return vmu_store_poll_swap(&g_store, writing); }
void vmu_port_set_maple_running(bool r) { vmu_store_set_maple_running(&g_store, r); }
vmu_store_status_t vmu_port_status(void) { return vmu_store_status(&g_store); }

void vmu_port_lcd_write(const uint8_t *bitmap192)
{
    __atomic_fetch_add(&g_lcd_seq, 1, __ATOMIC_ACQ_REL);        /* odd: being written */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    memcpy(g_lcd_buf, bitmap192, VMU_LCD_BYTES);
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    __atomic_fetch_add(&g_lcd_seq, 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_lcd_dirty, 1u, __ATOMIC_RELEASE);
}

/* The diagnostics log (maple.c) can also go to MAPLE_LOG_FILE in the card's root, so it can be read without a serial
 * cable. Off unless the card has a file called MAPLE_LOG_ON in its root (any content); then it starts afresh at each
 * power-on and stops at MAPLE_LOG_MAX bytes. Service loop. */
#define MAPLE_LOG_ON    "maple_log.on"
#define MAPLE_PAD_ON    "maple_pad.on"          /* also every change in what the console is sent */
#define MAPLE_LOG_FILE  "maple_log.txt"
#define MAPLE_LOG_MAX   (512u * 1024u)

static void log_to_card(const vmu_store_status_t *st)
{
    size_t len;
    const char *text = maple_port_log_text(&len);
    if (len == 0)
        return;
    if (g_log_enabled < 0 && st->sd_available)
    {
        g_log_enabled = sd_file_exists(MAPLE_LOG_ON) ? 1 : 0;
        if (g_log_enabled)
        {
            printf("[maple] %s found: logging to %s\n", MAPLE_LOG_ON, MAPLE_LOG_FILE);
            maple_port_set_pad_log(sd_file_exists(MAPLE_PAD_ON));
        }
    }
    if (g_log_enabled != 1 || !st->sd_available || g_log_written >= MAPLE_LOG_MAX)
    {
        maple_port_log_consumed();                  /* serial only */
        return;
    }
    if (!g_log_started)
    {
        static const char head[] = "Second Swirl receiver: Maple log since power-on\n";
        if (!sd_append_text(MAPLE_LOG_FILE, head, sizeof(head) - 1, true))
            return;                                 /* try again next time */
        g_log_started = true;
    }
    if (sd_append_text(MAPLE_LOG_FILE, text, len, false))
        g_log_written += (uint32_t)len;
    maple_port_log_consumed();                      /* written or not: never let it back up */
}

/* For the mirror's screen: is the console polling us (a Maple frame in the last second), and how many reports a second the
 * driving pad sends (counted over one-second windows; unknown while no pad is ready). */
static void link_info(uint32_t now, rx_pad_t pad)
{
    static uint32_t frames, frames_ms, win_ms, win_reports;
    static uint16_t rate = DW_LINK_RATE_UNKNOWN;
    static bool seen;
    uint32_t f = maple_port_frames_rx();
    if (f != frames) { frames = f; frames_ms = now; seen = true; }
    bool console = seen && (uint32_t)(now - frames_ms) < 1000u;

    rx_pad_info_t pi;
    rx_screen_pad_info(&pi);
    if (win_ms == 0 || (uint32_t)(now - win_ms) >= 1000u)
    {
        if (win_ms != 0)
        {
            uint32_t r = (pi.reports - win_reports) * 1000u / (uint32_t)(now - win_ms);
            rate = (uint16_t)(r < DW_LINK_RATE_UNKNOWN ? r : DW_LINK_RATE_UNKNOWN - 1);
        }
        win_ms = now | 1u;
        win_reports = pi.reports;
    }
    rx_link_set_info(console, pad == RX_PAD_READY ? rate : DW_LINK_RATE_UNKNOWN);
}

/* One round of core 1's slow work, about every 20 ms: saves, then the console's picture, the log, the screen, and the mirror */
void vmu_storage_service(void)
{
    sd_event_t card = sd_poll(be_now_ms());
    if (card != SD_EV_NONE)
        banks_used_restart();
    switch (card)
    {
    case SD_EV_GONE: vmu_store_attach_sd(&g_store, false); break;
    case SD_EV_NEW:  vmu_store_attach_sd(&g_store, true); break;
    case SD_EV_BACK: vmu_store_card_back(&g_store); break;
    default: break;
    }
    vmu_store_service(&g_store);

    /* The screen (I2C) used to be updated inside the Maple loop; it runs here now. Take a consistent copy of the latest
     * VMU image, then let the status screen send whatever changed. */
    if (__atomic_load_n(&g_lcd_dirty, __ATOMIC_ACQUIRE))
    {
        uint8_t local[VMU_LCD_BYTES];
        for (int tries = 0; tries < 4; tries++)
        {
            uint32_t s1 = __atomic_load_n(&g_lcd_seq, __ATOMIC_ACQUIRE);
            if (s1 & 1u)
                continue;
            memcpy(local, g_lcd_buf, sizeof(local));
            __atomic_thread_fence(__ATOMIC_ACQUIRE);
            if (__atomic_load_n(&g_lcd_seq, __ATOMIC_RELAXED) == s1)
            {
                __atomic_store_n(&g_lcd_dirty, 0u, __ATOMIC_RELEASE);
                memcpy(g_lcd_shown, local, sizeof(g_lcd_shown));
                g_lcd_have = true;
                break;
            }
        }
    }

    vmu_store_status_t st = vmu_store_status(&g_store);
    maple_port_log_misses();

    uint32_t now = be_now_ms();
    banks_used_step(&st);
    if (g_notice && (uint32_t)(now - g_notice_ms) >= NOTICE_MS && (int32_t)(now - g_notice_ms) > 0)
        g_notice = 0;
    st.notice = g_notice;
    if (g_recent_hash && st.sd_available && !st.busy && !st.sd_error)
    {
        games_note(g_recent_hash, g_recent_name);
        g_recent_hash = 0;                          /* noted or not: it is only a convenience */
    }
    maple_port_log_activity(now);
    log_to_card(&st);
    rx_screen_task(g_lcd_have ? g_lcd_shown : NULL, &st, now);
#if RX_DISPLAY_ST7789
    rx_tft_task(rx_screen_last_view(), &st, vmu_store_game_dir(&g_store), now);
#endif

    /* A Dreamwave controller with a screen gets the same picture and the game details (does nothing if none is linked). */
    link_info(now, rx_screen_last_view()->pad);
    rx_link_publish(rx_screen_last_view(), &st, vmu_store_game_dir(&g_store), now);
}
