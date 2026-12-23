/**
 * rx_link.h
 *
 * The receiver's side of the private channel to the mirror (protocol: dw_link_proto.h). The mirror began as Dreamwave, and
 * many names here still say so: "Dreamwave controller" means the mirror.
 *
 * When a controller called "Second Swirl..." or "Dreamwave..." (or one whose name Bluepad32 has not read yet) is ready as a gamepad, the receiver
 * opens an extra L2CAP channel to it on PSM 0x1003. Over it the receiver sends the VMU LCD image and a short status message
 * (controller, SD card, bank, game) whenever they change, so the controller's own screen can show what the receiver shows.
 * The controller can send back "next bank" (what SELECT+RB does on other pads) or "previous bank", and ask for the controller
 * state (what the Dreamcast is being sent) to be streamed while it shows its controller view.
 *
 * A controller that is not Dreamwave refuses the channel, and nothing else happens. One linked controller at a time.
 *
 * Threads: rx_link_device_* and the channel events run in the Bluetooth (BTstack) context. rx_link_publish() runs in the
 * storage service loop and takes the async context lock around anything it shares with them.
 */

#ifndef RX_LINK_H
#define RX_LINK_H

#include <stdint.h>
#include <stdbool.h>
#include "display/rx_screen_draw.h"
#include "maple/vmu_store.h"
#include "link/dw_link_proto.h"

#define RX_LINK_PAD_PERIOD_MS   33      /* controller state: about 30 updates a second, only when it changes */

/* ---- Bluetooth context (bt.c's Bluepad32 callbacks) ---- */
/** A gamepad is ready. `addr` is its 6-byte Bluetooth address, `name` its name ("" if not known). */
void rx_link_device_ready(const void *dev, const uint8_t addr[6], const char *name);
/** A gamepad went away. */
void rx_link_device_gone(const void *dev);
/** True if `dev` is a Dreamwave controller: the one the channel is open to, or `name` says so. BTstack context. */
bool rx_link_is_dreamwave(const void *dev, const char *name);

/* ---- service loop ---- */
/** Send whatever changed: the VMU image in `view`, the status built from `view`, `st` and the game folder, and (while
 *  the controller asks for it) the controller state, at most every RX_LINK_PAD_PERIOD_MS. Cheap. */
void rx_link_publish(const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir, uint32_t now_ms);

/** What the receiver measures for the mirror's screen, sent with the next status: whether the Dreamcast is polling it, and
 *  the driving pad's reports a second (DW_LINK_RATE_UNKNOWN if none). Service loop, before rx_link_publish(). */
void rx_link_set_info(bool console_active, uint16_t pad_reports_per_s);

/** Messages sent to the controller so far (diagnostics; read with the Bluetooth lock held). */
uint32_t rx_link_msgs_sent(void);

/** True while the channel is open. */
bool rx_link_is_open(void);

/** Pure: the status message for these inputs (exposed for tests). */
void rx_link_build_status(const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir, uint32_t now_ms,
                          dw_link_status_t *out);

#endif /* RX_LINK_H */
