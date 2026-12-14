/**
 * mpd.h
 *
 * Hardware-independent Maple bus *device* emulation for the Dreamwave receiver:
 * a standard controller on the main-peripheral address plus a VMU in sub-peripheral slot 1.
 *
 * The transport (PIO, GPIO direction, timing) is NOT in here. The PIO layer hands each complete
 * received wire frame to mpd_handle_frame() and transmits whatever it returns.
 *
 * Threading: designed for the Maple core (core1) to call mpd_handle_frame() while the Bluetooth core
 * (core0) calls mpd_set_pad() / mpd_set_vmu_present(). The pad state is two aligned 32-bit words, so
 * no lock is needed; a read racing a write can mix two adjacent updates for one frame, which is harmless.
 * The VMU image and write staging are touched only by mpd_handle_frame() (core1); other code should
 * only read the image after being told a block committed (see callbacks).
 *
 * Protocol facts used here come from the Sega "Maple Bus 1.0 VMU Hardware Specification" (device ID,
 * geometry, write format) and from the field layouts observable in the Linux VMU driver. See README.md
 * for the list of items that still need to be verified against a real console.
 */

#ifndef MPD_H
#define MPD_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "maple_wire.h"

/* ---- VMU geometry ---- */
#define MPD_VMU_BLOCK_SIZE    512
#define MPD_VMU_BLOCK_COUNT   256
#define MPD_VMU_IMAGE_SIZE    (MPD_VMU_BLOCK_SIZE * MPD_VMU_BLOCK_COUNT)   /* 128 KiB */
#define MPD_VMU_WRITE_PHASES  4
#define MPD_VMU_PHASE_BYTES   (MPD_VMU_BLOCK_SIZE / MPD_VMU_WRITE_PHASES)  /* 128 */
#define MPD_LCD_BYTES         192                                            /* 48x32, 1bpp */

/* ---- Controller button bits. On the bus a CLEAR bit means pressed. ---- */
#define MPD_BTN_C       (1u << 0)
#define MPD_BTN_B       (1u << 1)
#define MPD_BTN_A       (1u << 2)
#define MPD_BTN_START   (1u << 3)
#define MPD_BTN_UP      (1u << 4)
#define MPD_BTN_DOWN    (1u << 5)
#define MPD_BTN_LEFT    (1u << 6)
#define MPD_BTN_RIGHT   (1u << 7)
#define MPD_BTN_Z       (1u << 8)
#define MPD_BTN_Y       (1u << 9)
#define MPD_BTN_X       (1u << 10)
#define MPD_BTN_D       (1u << 11)

typedef struct {
    uint16_t buttons;       /* active-low, as sent on the bus (0xFFFF = nothing pressed) */
    uint8_t  trig_r;        /* 0..255 */
    uint8_t  trig_l;
    uint8_t  joy_x;         /* 0..255, 128 = centre */
    uint8_t  joy_y;
    uint8_t  joy_x2;
    uint8_t  joy_y2;
} mpd_pad_t;

/** Convenience: build the active-low bitfield from a mask of PRESSED buttons. */
static inline uint16_t mpd_buttons_from_pressed(uint16_t pressed_mask)
{
    return (uint16_t)~pressed_mask;
}

/* ---- Callbacks (all optional, all invoked from inside mpd_handle_frame) ---- */
typedef struct {
    /** A full 192-byte LCD image was written by the console. */
    void (*lcd_write)(void *ctx, const uint8_t bitmap[MPD_LCD_BYTES]);
    /** A complete block is about to be copied into the VMU image. Pairs with block_committed (seqlock-style hand-off). */
    void (*commit_begin)(void *ctx, uint16_t block);
    /** A complete 512-byte block was committed to the VMU image (mark it dirty for the SD flush). */
    void (*block_committed)(void *ctx, uint16_t block);
    /** Console set the VMU buzzer / alarm word (4 raw payload bytes). */
    void (*beep)(void *ctx, const uint8_t data[4]);
    /**
     * GET_CONDITION arrived: fill in the freshest controller state. If set, this is used instead of the value last
     * passed to mpd_set_pad(), so the platform can pull from its own source. Must be quick.
     */
    void (*get_pad)(void *ctx, mpd_pad_t *out);
    /**
     * A command this core does not know arrived (e.g. the OpenMenu GameID command). `slot` is the recipient's slot
     * (0x20 = main peripheral, 0x01 = VMU); `payload` is the memory-image payload (not byte-reversed). Return true to have
     * the core ACK it, false to answer "unknown command". Called before the reply is built: keep it tiny.
     */
    bool (*vendor_cmd)(void *ctx, uint8_t slot, uint8_t cmd, const uint8_t *payload, uint8_t words);
    /**
     * The console set the Puru Puru (Jump) Pack vibrating: `strength` 0 (stop) to 255, for `duration_ms` (then it stops by
     * itself unless the game sends another). Maple core: keep it tiny.
     */
    void (*vibrate)(void *ctx, uint8_t strength, uint16_t duration_ms);
    void *ctx;
} mpd_callbacks_t;

typedef struct {
    uint32_t frames_handled;    /* frames addressed to us and answered */
    uint32_t frames_ignored;    /* valid frames addressed to something else */
    uint32_t crc_errors;        /* checksum failures */
    uint32_t framing_errors;    /* length mismatch / malformed */
    uint32_t blocks_read;
    uint32_t blocks_written;
    uint32_t lcd_writes;
    uint32_t phase_errors;
    uint32_t file_errors;       /* FILE_ERROR responses sent */
} mpd_stats_t;

#define MPD_MISS_LOG 16
#define MPD_TRACE_LOG 64

typedef struct {
    mpd_callbacks_t cb;

    /* VMU */
    uint8_t *vmu;               /* MPD_VMU_IMAGE_SIZE bytes, owned by the caller */
    bool     vmu_present;

    /* Puru Puru Pack (sub-peripheral 2) */
    bool     rumble_present;
    /* Re-plug: while non-zero the VMU and the pack are reported unplugged; counts down once per controller poll answered.
     * A console that gave up on them after a lost frame (Windows CE does) then sees them inserted again. */
    volatile uint8_t subs_hidden;
    uint32_t replugs;           /* re-plugs done (diagnostics) */
    uint32_t vibset;            /* the last vibration setting the console sent (GET_CONDITION reports it back) */
    uint8_t  auto_stop;         /* auto-stop time: (n + 1) x 250 ms; the console can change it with BLOCK_WRITE */
    uint8_t  wr_stage[MPD_VMU_BLOCK_SIZE];
    bool     wr_active;
    uint16_t wr_block;
    uint8_t  wr_next_phase;
    int32_t  wr_last_done;      /* block most recently committed, or -1 */
    uint32_t last_error;        /* last FILE_ERROR code, 0 if none */
    uint8_t  clock[8];          /* time as last written by the console (year LE16, month, day, hour, min, sec, weekday) */
    uint8_t  lcd[MPD_LCD_BYTES];/* the LCD image as last written, read back by BLOCK_READ on the LCD function */

    /* Controller state (two words so updates are atomic per word) */
    volatile uint32_t pad_w0;   /* buttons | trig_r << 16 | trig_l << 24 */
    volatile uint32_t pad_w1;   /* joy_x | joy_y << 8 | joy_x2 << 16 | joy_y2 << 24 */

    mpd_stats_t stats;

    /* Commands answered "unknown command" or "function not supported", newest last, for diagnosing games that use
     * something this core does not implement. Written by the Maple core; read with mpd_miss_get() from anywhere. */
    struct { uint8_t slot, command, words; uint32_t func; } miss[MPD_MISS_LOG];
    volatile uint32_t miss_count;

    /* Every command addressed to us, by slot (0 = controller, 1 = VMU) and command (15 = anything above 14), and the last
     * frame addressed to something we don't emulate. Diagnostics only: read from anywhere, no locking. */
    volatile uint32_t cmd_seen[2][16];
    volatile uint8_t  ignored_last_dst, ignored_last_cmd;

    /* Every frame except the controller's GET_CONDITION polls, newest last: what was asked and what we answered (0 = no
     * answer). For working out what a game does before it decides there is no VMU. Read with mpd_trace_get(). */
    struct { uint8_t dst, command, words, reply; uint32_t w0, w1; } trace[MPD_TRACE_LOG];
    volatile uint32_t trace_count;

    /* Scratch frames, kept here so they don't live on the (small) core1 stack */
    mw_frame_t rx;
    mw_frame_t tx;
} mpd_t;

/**
 * Initialise. `vmu_image` must point to MPD_VMU_IMAGE_SIZE bytes (the active bank, loaded from SD
 * or a blank formatted image). Callbacks may be NULL. The VMU starts present.
 */
void mpd_init(mpd_t *d, uint8_t *vmu_image, const mpd_callbacks_t *cb);

/** Update the controller state (call from the Bluetooth side). */
void mpd_set_pad(mpd_t *d, const mpd_pad_t *pad);

/** Neutral pad: nothing pressed, sticks centred. */
mpd_pad_t mpd_pad_neutral(void);

/** Show/hide the VMU. While hidden, the controller's replies don't advertise it. */
void mpd_set_vmu_present(mpd_t *d, bool present);

/** Show/hide the Puru Puru Pack in slot 2 (off after mpd_init). */
void mpd_set_rumble_present(mpd_t *d, bool present);

/**
 * Unplug the VMU and the Puru Puru Pack for `polls` controller polls, then plug them back in, as if they had been pulled
 * out and reinserted. Any core may call it. A block write in progress is abandoned.
 */
void mpd_replug_subs(mpd_t *d, uint8_t polls);

/** Pure: the strength (0-255) and duration of a Puru Puru Pack vibration setting, as Flycast works them out. */
void mpd_vibration_decode(uint32_t vibset, uint8_t auto_stop, uint8_t *strength, uint16_t *duration_ms);

/** True while a four-phase block write is part-way through. Do not swap the VMU image pointer then. */
static inline bool mpd_write_in_progress(const mpd_t *d) { return d->wr_active; }

/**
 * Handle one received wire frame (header + payload + checksum, exactly as read_maple() leaves it).
 * Writes the wire reply into `out` and returns its length, or returns 0 if no reply should be sent
 * (bad frame, or addressed to another device).
 */
size_t mpd_handle_frame(mpd_t *d, const uint8_t *wire, size_t wire_len, uint8_t *out, size_t out_cap);

/** The n-th logged unanswered command (n counts from 0 since start-up). False if n is not (or no longer) in the log. */
/** Trace entry n (0 = first since start); false if not recorded or already overwritten. */
bool mpd_trace_get(const mpd_t *d, uint32_t n, uint8_t *dst, uint8_t *command, uint8_t *words, uint8_t *reply,
                   uint32_t *w0, uint32_t *w1);
bool mpd_miss_get(const mpd_t *d, uint32_t n, uint8_t *slot, uint8_t *command, uint8_t *words, uint32_t *func);

#endif // MPD_H
