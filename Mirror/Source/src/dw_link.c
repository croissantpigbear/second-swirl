/**
 * dw_link.c: see dw_link.h.
 *
 * Keeps the latest of everything the receiver sends (status, VMU picture, controller state) for the screens to read, and
 * a short queue of commands going the other way.
 */

#include "dw_link.h"
#include <string.h>
#include "btstack.h"
#include "pico/time.h"

#define CMD_QUEUE 4
#define PING_PERIOD_MS  1000    /* how often the round trip to the receiver is measured */
#define PING_GIVE_UP_MS 3000    /* no echo by then: that ping is lost, the next one is sent */

static uint16_t         s_cid;                  /* the open channel, 0 = none */
static bool             s_have_status;          /* the s_have_* flags: something has arrived on this channel */
static dw_link_status_t s_status;
static uint32_t         s_status_ms;            /* when it arrived */
static uint8_t          s_vmu[DW_LINK_VMU_BYTES];
static bool             s_have_vmu;
static bool             s_have_pad;
static dw_link_pad_t    s_pad;
static uint32_t         s_seq;                  /* counts changes: dw_link_seq() */
static bool             s_want_pad;             /* the screen wants the controller state streamed */
static uint16_t         s_cmds[CMD_QUEUE];      /* commands waiting for the radio, oldest first: cmd | argument << 8 */
static int              s_ncmds;
static uint8_t          s_ping_id;              /* id of the ping in flight (1..255) */
static bool             s_ping_out;
static uint32_t         s_ping_ms;              /* when it was queued */
static int32_t          s_latency_ms = -1;      /* last measured round trip, -1 = none yet on this channel */

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

/* Queue a command and ask BTstack for a turn to send it. It leaves in dw_link_on_can_send(). */
static void queue_cmd_arg(uint8_t cmd, uint8_t arg)
{
    if (!s_cid)
        return;
    if (s_ncmds == CMD_QUEUE)                   /* full: drop the oldest (a stale stream on/off or a bank press) */
    {
        memmove(s_cmds, s_cmds + 1, (CMD_QUEUE - 1) * sizeof(s_cmds[0]));
        s_ncmds--;
    }
    s_cmds[s_ncmds++] = (uint16_t)(cmd | arg << 8);
    l2cap_request_can_send_now_event(s_cid);
}
static void queue_cmd(uint8_t cmd) { queue_cmd_arg(cmd, 0); }

/* A new channel: nothing from the last one is still true */
void dw_link_on_open(uint16_t cid)
{
    s_cid = cid;
    s_ping_out = false;
    s_latency_ms = -1;
    s_have_status = false;
    s_have_pad = false;
    s_ncmds = 0;
    s_seq++;
    if (s_want_pad)
        queue_cmd(DW_LINK_CMD_PAD_STREAM_ON);   /* the receiver starts every channel with the stream off */
}

void dw_link_on_closed(void)
{
    s_cid = 0;
    s_ping_out = false;
    s_latency_ms = -1;
    s_have_status = false;
    s_have_vmu = false;                         /* no receiver, no picture: the receiver sends it again on the next channel */
    s_have_pad = false;
    s_ncmds = 0;
    s_seq++;
}

/* Counts as a change only if the picture really differs, so the screen isn't redrawn for nothing */
void dw_link_on_vmu(const uint8_t *img192)
{
    if (!s_have_vmu || memcmp(s_vmu, img192, sizeof(s_vmu)) != 0)
    {
        memcpy(s_vmu, img192, sizeof(s_vmu));
        s_have_vmu = true;
        s_seq++;
    }
}

/* A message other than the picture: the controller state (12 bytes) or the status (96). Each decoder checks length, magic
 * and version, so anything unknown is dropped. */
void dw_link_on_data(const uint8_t *p, uint16_t n)
{
    dw_link_pad_t pad;
    if (dw_link_pad_decode(p, n, &pad))
    {
        s_pad = pad;
        s_have_pad = true;
        return;
    }
    dw_link_status_t st;
    if (!dw_link_status_decode(p, n, &st))
        return;
    s_status_ms = now_ms();
    if (s_ping_out && st.ping_echo == s_ping_id)    /* the receiver has seen our ping: that is the round trip */
    {
        s_ping_out = false;
        s_latency_ms = (int32_t)(s_status_ms - s_ping_ms);
    }
    if (!s_have_status || memcmp(&st, &s_status, sizeof(st)) != 0)
        s_seq++;
    s_status = st;
    s_have_status = true;
}

/* Our turn: send the oldest command. If the send fails it stays queued. More waiting: ask for another turn. */
void dw_link_on_can_send(void)
{
    if (!s_cid || s_ncmds == 0)
        return;
    uint8_t m[DW_LINK_CMD_BYTES];
    dw_link_cmd_encode_arg((uint8_t)s_cmds[0], (uint8_t)(s_cmds[0] >> 8), m);
    if (l2cap_send(s_cid, m, DW_LINK_CMD_BYTES) == ERROR_CODE_SUCCESS)
    {
        memmove(s_cmds, s_cmds + 1, (size_t)(s_ncmds - 1) * sizeof(s_cmds[0]));
        s_ncmds--;
    }
    if (s_ncmds)
        l2cap_request_can_send_now_event(s_cid);
}

bool dw_link_connected(void) { return s_cid != 0; }

bool dw_link_status(dw_link_status_t *out, uint32_t *received_ms)
{
    if (!s_cid || !s_have_status)
        return false;
    *out = s_status;
    if (received_ms)
        *received_ms = s_status_ms;
    return true;
}

const uint8_t *dw_link_vmu(void) { return s_cid && s_have_vmu ? s_vmu : NULL; }

uint32_t dw_link_seq(void) { return s_seq; }

bool dw_link_send(uint8_t cmd)
{
    if (!s_cid)
        return false;
    queue_cmd(cmd);
    return true;
}

/* The wish is remembered in s_want_pad, so it is sent again if the receiver reconnects (dw_link_on_open) */
void dw_link_set_pad_stream(bool on)
{
    if (on == s_want_pad)
        return;
    s_want_pad = on;
    if (!on)
        s_have_pad = false;
    queue_cmd(on ? DW_LINK_CMD_PAD_STREAM_ON : DW_LINK_CMD_PAD_STREAM_OFF);
}

bool dw_link_pad(dw_link_pad_t *out)
{
    if (!s_cid || !s_want_pad || !s_have_pad)
        return false;
    *out = s_pad;
    return true;
}

/* Measures the round trip: send a ping with a new id, and the receiver puts that id in its next status. One ping at a time;
 * if the echo doesn't come within PING_GIVE_UP_MS that one is forgotten and the next is sent. */
void dw_link_task(void)
{
    if (!s_cid || !s_have_status)               /* the receiver answers pings from its first status on */
        return;
    uint32_t now = now_ms();
    if (s_ping_out && (uint32_t)(now - s_ping_ms) < PING_GIVE_UP_MS)
        return;
    if (!s_ping_out && (uint32_t)(now - s_ping_ms) < PING_PERIOD_MS)
        return;
    s_ping_id = (uint8_t)(s_ping_id % 255u + 1u);   /* 1..255: 0 means "no ping" in the status */
    s_ping_out = true;
    s_ping_ms = now;
    queue_cmd_arg(DW_LINK_CMD_PING, s_ping_id);
}

int32_t dw_link_latency_ms(void) { return s_cid ? s_latency_ms : -1; }
