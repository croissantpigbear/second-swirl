/**
 * vmu_port.h
 *
 * Internal interface between the replacement maple.c, the replacement vmu.c and bt.c. Not part of the original project's API.
 *
 *   [core0] = the Maple core: never blocks, never touches the SD card.
 *   [core1] = the Bluetooth core: bt.c's thread loop calls vmu_storage_service(); the only place card I/O happens. BTstack runs
 *             from the CYW43 background interrupt on the same core, so slow card writes never hold up Bluetooth.
 */

#ifndef VMU_PORT_H
#define VMU_PORT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "vmu_store.h"

/* ---- [core0] ---- */
uint8_t *vmu_port_live_image(void);
void     vmu_port_commit_begin(void);
void     vmu_port_commit_end(void);
void     vmu_port_lcd_write(const uint8_t *bitmap192);
void     vmu_port_note_game_id(const uint8_t *wire_bytes, size_t len);
void     vmu_port_note_game(const uint8_t *id, size_t id_len, const char *title, size_t title_len);
uint8_t *vmu_port_poll_swap(bool write_in_progress);
void     vmu_port_set_maple_running(bool running);

/* ---- [core1] ---- */
/** Call every ~20 ms from thread context on core 1. At most one blocking card operation, then the OLED status screen
 *  (display/rx_screen.c) sends whatever changed. */
void vmu_storage_service(void);

/* ---- any core ---- */
vmu_store_status_t vmu_port_status(void);
/** The Puru Puru Pack's latest vibration (strength 0-255, how long in ms; 0 = stop). The return value changes each time
 *  the console sets it. Any core. In maple.c. */
uint32_t maple_port_rumble(uint8_t *strength, uint16_t *ms);
/** Print any console command the Maple core could not answer (service loop). Implemented in maple.c. */
void maple_port_log_misses(void);
/** The log lines written since the last maple_port_log_consumed() (service loop). In maple.c. */
const char *maple_port_log_text(size_t *len);
/** Also log every change in what the console is sent ([pad] lines; off by default). Service loop. In maple.c. */
void maple_port_set_pad_log(bool on);
/** Add a line of your own to that log (service loop only). */
void maple_port_log_note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void maple_port_log_consumed(void);
/** Every 2 s while frames arrive: what the console asked for and any bus errors (service loop). In maple.c. */
void maple_port_log_activity(uint32_t now_ms);
/** Report the VMU and the rumble pack unplugged for a moment, then inserted again, so a game that lost them finds them
 *  again (SELECT + R2). Any core. In maple.c. */
void maple_port_replug(void);
/** Complete frames received from the console so far (it is talking to us while this goes up). */
uint32_t maple_port_frames_rx(void);
/** The bank "next"/"previous" should step from: the one last asked for while it is still on its way, else the live one. */
uint8_t vmu_port_step_base(void);

/* ---- game-specific stick fix (set by the service loop when a game starts, read in the Bluetooth context) ----
 * Sonic Adventure and Sonic Adventure 2 (Dreamcast) apply their stick dead zone wrongly: once either axis is past 12 (of
 * 127), they move BOTH axes 12 towards zero, and an axis that is exactly centred counts as positive, so it becomes -12.
 * Push straight forward and the game sees forward plus 12 to the left: a few degrees at full push, nearly a right angle at
 * a light push. (Reproduced in shaddatic/sa2b-input-controls, ic_sonicinput.c, CalcDreamcastDeadzone.) The fix sends each
 * axis already pushed out by that amount, so the game's own subtraction lands on what the stick really says.
 *
 * A stick at rest is sent as it is: the game leaves that alone too. It matters because parts of these games read the stick
 * without the bug, and to them the pushed-out values are real: sent all the time, they steered the plane in Sonic Adventure's
 * flying stage into a corner by themselves. Such a part still sees a centred axis 12 off while the other one is pushed, so the
 * fix can also be switched off: SELECT + d-pad down (up: on again), or for good on the settings page. */
#define GAME_STICK_FIX_SONIC_DZ 12
extern volatile uint8_t g_game_stick_fix;   /* the game's dead zone to undo (0 = off) */

/** One stick axis (0-255, 128 centre) as it must be sent for a game with that dead-zone bug of size dz. Pure. */
static inline uint8_t game_stick_fix(uint8_t v, uint8_t dz)
{
    if (dz == 0 || dz >= 100)
        return v;
    int d = (int)v - 128, out;
    if (d >= 0)
        out = dz + (d * (127 - dz) + 63) / 127;         /* 0 -> dz (the game takes it back to 0), 127 -> 127 */
    else
        out = -(int)dz - ((-d) * (128 - dz) + 64) / 128; /* -128 -> -128 */
    if (out > 127) out = 127;
    if (out < -128) out = -128;
    return (uint8_t)(out + 128);
}

/** Both axes of a stick. */
static inline void game_stick_fix_xy(uint8_t *x, uint8_t *y, uint8_t dz)
{
    if (*x == 128 && *y == 128)
        return;
    *x = game_stick_fix(*x, dz);
    *y = game_stick_fix(*y, dz);
}

/** Switch the fix on or off by hand, until another game starts. Any core. The screens say so for a moment. */
void vmu_port_set_stick_fix(bool on);

/** True if a game with this title needs the fix (Sonic Adventure, Sonic Adventure 2: any region). Pure. */
bool game_stick_fix_title(const char *title);

#endif /* VMU_PORT_H */
