/**
 * rx_link.c: see rx_link.h.
 *
 * The service loop (rx_link_publish) works out what the mirror should be told, compares it with what was last sent, and leaves
 * anything new in the ..._out buffers. Bluetooth then says when it has room (CAN_SEND_NOW) and the waiting messages go out one
 * at a time. A newer version simply replaces one still waiting, so a slow radio never builds up a queue.
 */

#include "link/rx_link.h"
#include "maple/vmu.h"
#include "maple/vmu_port.h"
#include "controller.h"

#include <stdio.h>
#include <string.h>
#include "btstack.h"

/* Everything shared between the service loop and the Bluetooth context is touched only with the async context lock held
 * (the Bluetooth context always runs with it held). Tests replace the lock. */
#ifndef RX_LINK_LOCK
#include "pico/cyw43_arch.h"
#define RX_LINK_LOCK()      async_context_acquire_lock_blocking(cyw43_arch_async_context())
#define RX_LINK_UNLOCK()    async_context_release_lock(cyw43_arch_async_context())
#endif

typedef enum { LINK_IDLE = 0, LINK_OPENING, LINK_OPEN } link_state_t;

/* ---- shared (lock) ---- */
static link_state_t s_state;
static const void  *s_dev;              /* the gamepad the channel belongs to */
static uint16_t     s_cid;
static uint32_t     s_gen;              /* +1 each time a channel opens: the service loop then sends everything again */
static uint8_t      s_vmu_out[DW_LINK_VMU_BYTES];
static bool         s_vmu_pending;
static uint8_t      s_status_out[DW_LINK_STATUS_BYTES];
static bool         s_status_pending;
static bool         s_can_send_requested;
static bool         s_pad_stream;       /* the controller wants the controller state */
static uint8_t      s_pad_out[DW_LINK_PAD_BYTES];
static bool         s_pad_pending;
static uint32_t     s_msgs_sent;        /* messages sent on the channel (diagnostics) */
static uint8_t      s_ping_echo;        /* the last ping id the mirror sent (BTstack context), echoed in the status */
static bool         s_console_active;   /* set from the service loop (rx_link_set_info) */
static uint16_t     s_pad_rate = DW_LINK_RATE_UNKNOWN;

/* ---- service loop only ---- */
static uint32_t     s_gen_sent;
static bool         s_sent_valid;
static uint8_t      s_vmu_sent[DW_LINK_VMU_BYTES];
static bool         s_vmu_sent_valid;
static uint8_t      s_status_sent[DW_LINK_STATUS_BYTES];
static bool         s_pad_was_streaming;
static uint8_t      s_pad_sent[DW_LINK_PAD_BYTES];
static uint32_t     s_pad_sent_ms;

/* ------------------------------------------------------------------------------------------------ Bluetooth context */

/* No channel. (..._locked: call with the lock held.) */
static void reset_locked(void)
{
    s_ping_echo = 0;
    s_state = LINK_IDLE;
    s_dev = NULL;
    s_cid = 0;
    s_vmu_pending = s_status_pending = s_can_send_requested = false;
    s_pad_stream = s_pad_pending = false;
}

/* Ask for a turn to send, if something is waiting and we haven't asked already */
static void request_send_locked(void)
{
    if (s_state == LINK_OPEN && !s_can_send_requested && (s_vmu_pending || s_status_pending || s_pad_pending))
    {
        s_can_send_requested = true;
        l2cap_request_can_send_now_event(s_cid);
    }
}

/* Something the mirror asked for */
static void on_command(uint8_t cmd, uint8_t arg)
{
    if (cmd == DW_LINK_CMD_PING)
    {
        s_ping_echo = arg;                      /* goes out in the next status (the service loop sees it changed) */
        return;
    }
    if (cmd == DW_LINK_CMD_NEXT_BANK)
    {
        uint8_t next = (uint8_t)((vmu_port_step_base() + 1) % 10);
        printf("[link] controller asked for the next bank: %u\n", next);
        vmu_set_bank(next);                     /* non-blocking, as SELECT+RB */
    }
    else if (cmd == DW_LINK_CMD_PREV_BANK)
    {
        uint8_t prev = (uint8_t)((vmu_port_step_base() + 9) % 10);
        printf("[link] controller asked for the previous bank: %u\n", prev);
        vmu_set_bank(prev);
    }
    else if (cmd == DW_LINK_CMD_PAD_STREAM_ON)
        s_pad_stream = true;
    else if (cmd == DW_LINK_CMD_PAD_STREAM_OFF)
    {
        s_pad_stream = false;
        s_pad_pending = false;
    }
}

/* The channel's events and messages, from BTstack */
static void packet_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    if (packet_type == L2CAP_DATA_PACKET)
    {
        if (s_state == LINK_OPEN && channel == s_cid)
        {
            uint8_t cmd = dw_link_cmd_decode(packet, size);
            if (cmd)
                on_command(cmd, dw_link_cmd_arg(packet));
        }
        return;
    }
    if (packet_type != HCI_EVENT_PACKET)
        return;

    switch (hci_event_packet_get_type(packet))
    {
    case L2CAP_EVENT_CHANNEL_OPENED:
        if (s_state != LINK_OPENING)
            break;
        if (l2cap_event_channel_opened_get_status(packet) == ERROR_CODE_SUCCESS)
        {
            s_cid = l2cap_event_channel_opened_get_local_cid(packet);
            s_state = LINK_OPEN;
            s_gen++;
            printf("[link] channel to the controller open\n");
        }
        else
        {
            printf("[link] controller has no mirror channel (status 0x%02x)\n", l2cap_event_channel_opened_get_status(packet));
            reset_locked();
        }
        break;

    case L2CAP_EVENT_CHANNEL_CLOSED:
        if (s_state != LINK_IDLE && l2cap_event_channel_closed_get_local_cid(packet) == s_cid)
        {
            printf("[link] channel closed\n");
            reset_locked();
        }
        break;

    case L2CAP_EVENT_CAN_SEND_NOW:
        if (s_state != LINK_OPEN || l2cap_event_can_send_now_get_local_cid(packet) != s_cid)
            break;
        s_can_send_requested = false;
        if (s_pad_pending)                      /* controller state first: it is the one you watch move */
        {
            if (l2cap_send(s_cid, s_pad_out, DW_LINK_PAD_BYTES) == ERROR_CODE_SUCCESS)
                s_pad_pending = false, s_msgs_sent++;
        }
        else if (s_vmu_pending)                 /* then the picture: the status says it has been sent */
        {
            if (l2cap_send(s_cid, s_vmu_out, DW_LINK_VMU_BYTES) == ERROR_CODE_SUCCESS)
                s_vmu_pending = false, s_msgs_sent++;
        }
        else if (s_status_pending)
        {
            if (l2cap_send(s_cid, s_status_out, DW_LINK_STATUS_BYTES) == ERROR_CODE_SUCCESS)
                s_status_pending = false, s_msgs_sent++;
        }
        request_send_locked();                  /* more to send, or a send that failed: ask again */
        break;

    default:
        break;
    }
}

/* The Second Swirl mirror calls itself "Second Swirl Mirror"; builds from before the rename called it "Dreamwave Controller". */
static bool name_is_mirror(const char *name)
{
    for (const char *p = name; *p; p++)
        if (strncmp(p, "Second Swirl", 12) == 0 || strncmp(p, "Dreamwave", 9) == 0)
            return true;
    return false;
}

static bool looks_like_dreamwave(const char *name)
{
    if (!name || !name[0])
        return true;                            /* name not read yet (e.g. a reconnect): try; anything else just refuses */
    return name_is_mirror(name);
}

void rx_link_device_ready(const void *dev, const uint8_t addr[6], const char *name)
{
    if (s_state != LINK_IDLE || !dev || !looks_like_dreamwave(name))
        return;
    bd_addr_t a;
    memcpy(a, addr, sizeof(a));
    uint16_t cid = 0;
    if (l2cap_create_channel(packet_handler, a, DW_LINK_PSM, DW_LINK_MTU, &cid) == ERROR_CODE_SUCCESS)
    {
        s_state = LINK_OPENING;
        s_dev = dev;
        s_cid = cid;
        printf("[link] opening the mirror channel to %s\n", name && name[0] ? name : "the controller");
    }
}

bool rx_link_is_dreamwave(const void *dev, const char *name)
{
    if (dev && dev == s_dev && s_state == LINK_OPEN)     /* it accepted the Dreamwave channel */
        return true;
    if (!name)
        return false;
    return name_is_mirror(name);
}

void rx_link_device_gone(const void *dev)
{
    if (dev && dev == s_dev)
        reset_locked();                         /* the channel goes with the connection; its close event finds nothing */
}

/* ------------------------------------------------------------------------------------------------ service loop */

void rx_link_build_status(const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir, uint32_t now_ms,
                          dw_link_status_t *out)
{
    memset(out, 0, sizeof(*out));
    out->pad = (uint8_t)view->pad;
    out->sd = (uint8_t)view->sd;
    out->bank = view->bank;
    out->switching = view->switching;
    out->next_bank = view->next_bank;
    out->sd_available = st->sd_available;
    out->sd_error = st->sd_error;
    out->dirty = st->dirty;
    out->have_vmu = view->vmu != NULL;
    out->pad_battery = view->pad == RX_PAD_READY ? view->pad_battery : 0;
    out->banks_known = view->banks_known;
    out->banks_used = view->banks_used;
    out->notice = view->notice;
    out->saves = st->saves;
    out->loads = st->loads;
    out->saved_age_s = DW_LINK_SAVED_AGE_UNKNOWN;
    if (st->saved_known)
    {
        uint32_t age = (now_ms - st->saved_at_ms) / 1000u;
        out->saved_age_s = (uint16_t)(age < DW_LINK_SAVED_AGE_UNKNOWN ? age : DW_LINK_SAVED_AGE_UNKNOWN - 1);
    }
    out->game_known = dw_link_split_game_dir(game_dir, out->game_id, sizeof(out->game_id), out->title, sizeof(out->title));
}

uint32_t rx_link_msgs_sent(void)
{
    return s_msgs_sent;
}

bool rx_link_is_open(void)
{
    RX_LINK_LOCK();
    bool open = s_state == LINK_OPEN;
    RX_LINK_UNLOCK();
    return open;
}

void rx_link_publish(const rx_screen_view_t *view, const vmu_store_status_t *st, const char *game_dir, uint32_t now_ms)
{
    dw_link_status_t ls;
    uint8_t status[DW_LINK_STATUS_BYTES];
    rx_link_build_status(view, st, game_dir, now_ms, &ls);

    RX_LINK_LOCK();
    if (s_state != LINK_OPEN)
    {
        RX_LINK_UNLOCK();
        return;
    }
    ls.console_active = s_console_active;
    ls.pad_reports_per_s = s_pad_rate;
    ls.ping_echo = s_ping_echo;
    dw_link_status_encode(&ls, status);
    if (s_gen != s_gen_sent)                    /* a new channel: send everything */
    {
        s_gen_sent = s_gen;
        s_sent_valid = false;
        s_vmu_sent_valid = false;
    }
    if (view->vmu && (!s_vmu_sent_valid || memcmp(view->vmu, s_vmu_sent, DW_LINK_VMU_BYTES) != 0))
    {
        memcpy(s_vmu_sent, view->vmu, DW_LINK_VMU_BYTES);
        memcpy(s_vmu_out, view->vmu, DW_LINK_VMU_BYTES);
        s_vmu_sent_valid = true;
        s_vmu_pending = true;
    }
    if (!s_sent_valid || memcmp(status, s_status_sent, sizeof(status)) != 0)
    {
        memcpy(s_status_sent, status, sizeof(status));
        memcpy(s_status_out, status, sizeof(status));
        s_sent_valid = true;
        s_status_pending = true;
    }
    if (s_pad_stream)
    {
        dw_link_pad_t pad;
        dc_controller_state_t cs;
        uint8_t m[DW_LINK_PAD_BYTES];
        controller_state_read(&cs);
        pad.buttons = cs.buttons;
        pad.right_trigger = cs.right_trigger; pad.left_trigger = cs.left_trigger;
        pad.joy_x = cs.joy_x; pad.joy_y = cs.joy_y; pad.joy2_x = cs.joy2_x; pad.joy2_y = cs.joy2_y;
        dw_link_pad_encode(&pad, m);
        bool fresh = !s_pad_was_streaming;      /* just asked for: send the current state straight away */
        if (fresh || ((uint32_t)(now_ms - s_pad_sent_ms) >= RX_LINK_PAD_PERIOD_MS && memcmp(m, s_pad_sent, sizeof(m)) != 0))
        {
            memcpy(s_pad_sent, m, sizeof(m));
            memcpy(s_pad_out, m, sizeof(m));
            s_pad_sent_ms = now_ms;
            s_pad_pending = true;
        }
    }
    s_pad_was_streaming = s_pad_stream;
    request_send_locked();
    RX_LINK_UNLOCK();
}

void rx_link_set_info(bool console_active, uint16_t pad_reports_per_s)
{
    RX_LINK_LOCK();
    s_console_active = console_active;
    s_pad_rate = pad_reports_per_s;
    RX_LINK_UNLOCK();
}
