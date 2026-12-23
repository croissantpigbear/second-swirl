/**
 * dw_link_proto.h
 *
 * The private Bluetooth channel between the Second Swirl receiver and the mirror (first written for Dreamwave). The receiver opens it (L2CAP,
 * PSM 0x1003) once the controller is connected as a gamepad. The same file is in both firmwares; keep the copies identical.
 *
 *   receiver -> controller
 *     192 bytes   the VMU LCD image exactly as the console sent it (48x32, 1 bpp, MSB left, set = dark, console order).
 *                 This is what Dreamwave has always accepted on this channel: it also goes to a real VMU in the controller.
 *     96 bytes    status, "DWS" + version (below)
 *     12 bytes    controller state, "DWP" + version: what the receiver is sending the Dreamcast right now, ~30 a second,
 *                 only between the controller's PAD_STREAM_ON and PAD_STREAM_OFF (for its controller view)
 *
 *   controller -> receiver
 *     8 bytes     command, "DWC" + version, then the command byte (DW_LINK_CMD_*) and one argument byte
 *                 (DW_LINK_CMD_PING: an id the receiver echoes in its next status, so the mirror can time the round trip)
 *
 * Every message is one L2CAP packet, told apart by its length and magic. Unknown lengths or versions are ignored.
 * Multi-byte numbers are little-endian. Strings are NUL-padded and need not be NUL-terminated at full length.
 */

#ifndef DW_LINK_PROTO_H
#define DW_LINK_PROTO_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define DW_LINK_PSM             0x1003
#define DW_LINK_MTU             256
#define DW_LINK_VERSION         1

#define DW_LINK_VMU_BYTES       192
#define DW_LINK_STATUS_BYTES    96
#define DW_LINK_CMD_BYTES       8
#define DW_LINK_PAD_BYTES       12

#define DW_LINK_ID_MAX          16
#define DW_LINK_TITLE_MAX       48

/* What the receiver's screen shows for its controller and SD card (same numbers as the receiver's rx_pad_t / rx_sd_t). */
enum { DW_LINK_PAD_NONE = 0, DW_LINK_PAD_LINKING, DW_LINK_PAD_READY };
enum { DW_LINK_SD_NONE = 0, DW_LINK_SD_OK, DW_LINK_SD_UNSAVED, DW_LINK_SD_WRITING, DW_LINK_SD_READING, DW_LINK_SD_ERROR };

enum { DW_LINK_CMD_NEXT_BANK = 1, DW_LINK_CMD_PAD_STREAM_ON = 2, DW_LINK_CMD_PAD_STREAM_OFF = 3, DW_LINK_CMD_PREV_BANK = 4,
       DW_LINK_CMD_PING = 5 };

/* The Dreamcast controller state, as in a Maple GET_CONDITION reply. Buttons are active low (bit clear = pressed). */
#define DW_LINK_BTN_C       (1u << 0)
#define DW_LINK_BTN_B       (1u << 1)
#define DW_LINK_BTN_A       (1u << 2)
#define DW_LINK_BTN_START   (1u << 3)
#define DW_LINK_BTN_UP      (1u << 4)
#define DW_LINK_BTN_DOWN    (1u << 5)
#define DW_LINK_BTN_LEFT    (1u << 6)
#define DW_LINK_BTN_RIGHT   (1u << 7)
#define DW_LINK_BTN_Z       (1u << 8)
#define DW_LINK_BTN_Y       (1u << 9)
#define DW_LINK_BTN_X       (1u << 10)
#define DW_LINK_BTN_D       (1u << 11)

typedef struct {
    uint16_t buttons;           /* DW_LINK_BTN_*, active low */
    uint8_t  right_trigger, left_trigger;
    uint8_t  joy_x, joy_y, joy2_x, joy2_y;   /* 128 = centre */
} dw_link_pad_t;

#define DW_LINK_SAVED_AGE_UNKNOWN 0xFFFFu
#define DW_LINK_RATE_UNKNOWN      0xFFFFu

typedef struct {
    uint8_t  pad;               /* DW_LINK_PAD_* */
    uint8_t  sd;                /* DW_LINK_SD_*, as the receiver's screen shows it (includes the read/write arrow) */
    uint8_t  bank;              /* 0-9 */
    uint8_t  next_bank;         /* target while switching */
    bool     switching;
    bool     sd_available;
    bool     sd_error;
    bool     dirty;             /* changes not yet on the card */
    bool     have_vmu;          /* the console has drawn on the VMU screen (an image follows / has been sent) */
    bool     game_known;        /* game_id (and maybe title) are set */
    uint16_t saved_age_s;       /* seconds since the last completed save, DW_LINK_SAVED_AGE_UNKNOWN if none */
    uint32_t saves, loads;
    char     game_id[DW_LINK_ID_MAX + 1];
    char     title[DW_LINK_TITLE_MAX + 1];
    /* Added after version 1 shipped, in bytes it left at zero (older firmware ignores them; from older firmware they
     * read as: console not talking, rate unknown, no echo). */
    bool     console_active;    /* the Dreamcast is polling the receiver (Maple frames in the last second) */
    uint16_t pad_reports_per_s; /* reports a second from the pad driving the console, DW_LINK_RATE_UNKNOWN if none */
    uint8_t  ping_echo;         /* the id of the last DW_LINK_CMD_PING received, 0 = none */
    uint8_t  pad_battery;       /* the pad's battery as it reports it: 0 = not reported, 1 (empty) .. 255 (full) */
    bool     banks_known;       /* the receiver has looked at all ten banks: banks_used is right */
    uint16_t banks_used;        /* bit n: bank n holds a save */
    uint8_t  notice;            /* a message to show while it is set (rx_screen_draw.h's RX_NOTICE_*), 0 = none */
} dw_link_status_t;

/* ---- status ---- */

static inline void dw_link__put32(uint8_t *p, uint32_t v)
{ p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static inline uint32_t dw_link__get32(const uint8_t *p)
{ return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static inline void dw_link__put_str(uint8_t *dst, size_t cap, const char *s)
{
    size_t n = 0;
    while (s && n < cap && s[n]) { dst[n] = (uint8_t)s[n]; n++; }
    while (n < cap) dst[n++] = 0;
}
static inline void dw_link__get_str(char *dst, size_t cap, const uint8_t *src)
{
    size_t n = 0;
    for (; n < cap && src[n]; n++)
        dst[n] = (src[n] >= 0x20 && src[n] < 0x7F) ? (char)src[n] : '?';
    dst[n] = '\0';
}

static inline void dw_link_status_encode(const dw_link_status_t *s, uint8_t out[DW_LINK_STATUS_BYTES])
{
    memset(out, 0, DW_LINK_STATUS_BYTES);
    out[0] = 'D'; out[1] = 'W'; out[2] = 'S'; out[3] = DW_LINK_VERSION;
    out[4] = s->pad;
    out[5] = s->sd;
    out[6] = s->bank;
    out[7] = (uint8_t)((s->switching ? 1u : 0) | (s->sd_available ? 2u : 0) | (s->sd_error ? 4u : 0) | (s->dirty ? 8u : 0) |
                       (s->have_vmu ? 16u : 0) | (s->game_known ? 32u : 0));
    out[8] = s->next_bank;
    out[9] = (uint8_t)((s->console_active ? 1u : 0) | (s->pad_reports_per_s != DW_LINK_RATE_UNKNOWN ? 2u : 0) |
                       (s->banks_known ? 4u : 0));
    out[10] = (uint8_t)s->saved_age_s; out[11] = (uint8_t)(s->saved_age_s >> 8);
    dw_link__put32(out + 12, s->saves);
    dw_link__put32(out + 16, s->loads);
    dw_link__put_str(out + 20, DW_LINK_ID_MAX, s->game_id);
    dw_link__put_str(out + 36, DW_LINK_TITLE_MAX, s->title);
    out[84] = (uint8_t)s->pad_reports_per_s; out[85] = (uint8_t)(s->pad_reports_per_s >> 8);
    out[86] = s->ping_echo;
    out[87] = s->pad_battery;
    out[88] = (uint8_t)s->banks_used; out[89] = (uint8_t)(s->banks_used >> 8);
    out[90] = s->notice;
}

/** True if `p` (n bytes) is a status message this version understands; fills `s`. */
static inline bool dw_link_status_decode(const uint8_t *p, size_t n, dw_link_status_t *s)
{
    if (n != DW_LINK_STATUS_BYTES || p[0] != 'D' || p[1] != 'W' || p[2] != 'S' || p[3] != DW_LINK_VERSION)
        return false;
    memset(s, 0, sizeof(*s));
    s->pad = p[4] <= DW_LINK_PAD_READY ? p[4] : DW_LINK_PAD_NONE;
    s->sd = p[5] <= DW_LINK_SD_ERROR ? p[5] : DW_LINK_SD_NONE;
    s->bank = p[6] <= 9 ? p[6] : 0;
    s->switching = p[7] & 1u;
    s->sd_available = (p[7] & 2u) != 0;
    s->sd_error = (p[7] & 4u) != 0;
    s->dirty = (p[7] & 8u) != 0;
    s->have_vmu = (p[7] & 16u) != 0;
    s->game_known = (p[7] & 32u) != 0;
    s->next_bank = p[8] <= 9 ? p[8] : 0;
    s->saved_age_s = (uint16_t)(p[10] | p[11] << 8);
    s->saves = dw_link__get32(p + 12);
    s->loads = dw_link__get32(p + 16);
    dw_link__get_str(s->game_id, DW_LINK_ID_MAX, p + 20);
    dw_link__get_str(s->title, DW_LINK_TITLE_MAX, p + 36);
    s->console_active = (p[9] & 1u) != 0;
    s->pad_reports_per_s = (p[9] & 2u) ? (uint16_t)(p[84] | p[85] << 8) : DW_LINK_RATE_UNKNOWN;
    s->ping_echo = p[86];
    s->pad_battery = p[87];
    s->banks_known = (p[9] & 4u) != 0;
    s->banks_used = (uint16_t)((p[88] | p[89] << 8) & 0x3FF);
    s->notice = p[90];
    return true;
}

/* ---- controller state ---- */

static inline void dw_link_pad_encode(const dw_link_pad_t *p, uint8_t out[DW_LINK_PAD_BYTES])
{
    out[0] = 'D'; out[1] = 'W'; out[2] = 'P'; out[3] = DW_LINK_VERSION;
    out[4] = (uint8_t)p->buttons; out[5] = (uint8_t)(p->buttons >> 8);
    out[6] = p->right_trigger; out[7] = p->left_trigger;
    out[8] = p->joy_x; out[9] = p->joy_y; out[10] = p->joy2_x; out[11] = p->joy2_y;
}

static inline bool dw_link_pad_decode(const uint8_t *m, size_t n, dw_link_pad_t *p)
{
    if (n != DW_LINK_PAD_BYTES || m[0] != 'D' || m[1] != 'W' || m[2] != 'P' || m[3] != DW_LINK_VERSION)
        return false;
    p->buttons = (uint16_t)(m[4] | m[5] << 8);
    p->right_trigger = m[6]; p->left_trigger = m[7];
    p->joy_x = m[8]; p->joy_y = m[9]; p->joy2_x = m[10]; p->joy2_y = m[11];
    return true;
}

/* ---- commands ---- */

static inline void dw_link_cmd_encode_arg(uint8_t cmd, uint8_t arg, uint8_t out[DW_LINK_CMD_BYTES])
{
    memset(out, 0, DW_LINK_CMD_BYTES);
    out[0] = 'D'; out[1] = 'W'; out[2] = 'C'; out[3] = DW_LINK_VERSION; out[4] = cmd; out[5] = arg;
}
static inline void dw_link_cmd_encode(uint8_t cmd, uint8_t out[DW_LINK_CMD_BYTES]) { dw_link_cmd_encode_arg(cmd, 0, out); }

/** The command byte, or 0 if `p` is not a command message. */
static inline uint8_t dw_link_cmd_decode(const uint8_t *p, size_t n)
{
    if (n != DW_LINK_CMD_BYTES || p[0] != 'D' || p[1] != 'W' || p[2] != 'C' || p[3] != DW_LINK_VERSION)
        return 0;
    return p[4];
}
/** The command's argument byte (call only after dw_link_cmd_decode() returned non-zero). */
static inline uint8_t dw_link_cmd_arg(const uint8_t *p) { return p[5]; }

/* ---- the game folder name "<title> (<ID>)" or "<ID>" -> title and ID ---- */

/** Split the last part of a receiver game folder ("VMU/Sonic Adventure (T-8101N)") into title and ID. False if empty. */
static inline bool dw_link_split_game_dir(const char *dir, char *id, size_t id_cap, char *title, size_t title_cap)
{
    id[0] = title[0] = '\0';
    if (!dir || !dir[0])
        return false;
    const char *leaf = dir, *p;
    for (p = dir; *p; p++)
        if (*p == '/') leaf = p + 1;
    size_t n = strlen(leaf);
    if (n == 0)
        return false;
    const char *open = NULL;
    if (leaf[n - 1] == ')')
        for (p = leaf + n - 1; p > leaf; p--)
            if (*p == '(' && p[-1] == ' ') { open = p; break; }
    const char *ids = open ? open + 1 : leaf;
    size_t idn = open ? (size_t)(leaf + n - 1 - ids) : n;
    size_t tn = open ? (size_t)(open - 1 - leaf) : 0;
    if (idn >= id_cap) idn = id_cap - 1;
    memcpy(id, ids, idn); id[idn] = '\0';
    if (tn >= title_cap) tn = title_cap - 1;
    memcpy(title, leaf, tn); title[tn] = '\0';
    return idn > 0;
}

#endif /* DW_LINK_PROTO_H */
