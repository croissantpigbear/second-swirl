/**
 * dw_link.h
 *
 * The controller's side of the private channel from the Maple receiver (protocol: link/dw_link_proto.h). The receiver
 * opens it; dw_bt_hid.c's L2CAP handler passes the events and messages here. Everything runs on core0 (Bluetooth loop).
 */

#ifndef DW_LINK_H
#define DW_LINK_H

#include <stdint.h>
#include <stdbool.h>
#include "link/dw_link_proto.h"

/* ---- from the L2CAP handler ---- (cid: the channel's number) */
void dw_link_on_open(uint16_t cid);
void dw_link_on_closed(void);
void dw_link_on_vmu(const uint8_t *img192);             /* the 192-byte picture, console order */
void dw_link_on_data(const uint8_t *p, uint16_t n);     /* anything else */
void dw_link_on_can_send(void);                         /* the radio can take a message now */

/* ---- for the screens ---- */
/** True while the receiver's channel is open. */
bool dw_link_connected(void);
/** The last status, and when it arrived (ms since boot). False if none on this channel yet. */
bool dw_link_status(dw_link_status_t *out, uint32_t *received_ms);
/** The last VMU picture (console order), or NULL if none has arrived on this channel. Forgotten when the channel closes:
 *  the receiver sends it again on the next one. */
const uint8_t *dw_link_vmu(void);
/** Changes whenever anything above changes, so a screen can tell cheaply whether there is something new. */
uint32_t dw_link_seq(void);

/** Call on every pass of the main loop: pings the receiver once a second to measure the round trip. */
void dw_link_task(void);
/** The last measured round trip to the receiver and back, in ms; -1 if not measured yet on this channel. */
int32_t dw_link_latency_ms(void);

/** Ask the receiver for something (DW_LINK_CMD_*). False if there is no channel. */
bool dw_link_send(uint8_t cmd);

/** Ask for the controller state (what the receiver sends the Dreamcast) to be streamed, or stop it. Remembered across
 *  reconnects. */
void dw_link_set_pad_stream(bool on);
/** The latest streamed controller state. False if not streaming or nothing has arrived yet. */
bool dw_link_pad(dw_link_pad_t *out);

#endif /* DW_LINK_H */
