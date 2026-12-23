/**
 * mpd.c
 *
 * What a Dreamcast controller with a VMU and a rumble pack in it answers to the console. No hardware here: bytes in, bytes out,
 * so all of it runs in the tests. See mpd.h.
 *
 * One frame: mpd_handle_frame() checks it, looks at the address (controller, slot 1 = VMU, slot 2 = rumble pack) and calls
 * that device's handler, which picks the answer by command. Numbers in a Maple frame are a mix of byte orders; the put_ and
 * get_ helpers say which.
 *
 * All payload buffers here are in the "memory image" layout used by the Sega documents; maple_wire.c
 * converts to and from the byte-reversed wire order.
 */

#include <string.h>
#include "mpd.h"
#include "mpd_platform.h"

/* ---- Addressing ---- */
#define ADDR_PORT_MASK   0xC0   /* top two bits select the console port (A..D) */
#define ADDR_SLOT_MASK   0x3F
#define ADDR_MAIN        0x20   /* main peripheral (the controller) */
#define ADDR_SUB1        0x01   /* sub-peripheral slot 1 (the VMU) */
#define ADDR_SUB2        0x02   /* sub-peripheral slot 2 (the Puru Puru Pack) */

/* ---- Commands ---- */
#define CMD_DEVICE_INFO       1
#define CMD_ALL_INFO          2     /* extended device info (KallistiOS: MAPLE_COMMAND_ALLINFO) */
#define CMD_RESET_DEVICE      3
#define CMD_SHUTDOWN_DEVICE   4
#define CMD_DEVICE_INFO_RESP  5
#define CMD_ALL_INFO_RESP     6
#define CMD_ACK               7
#define CMD_DATA_TRANSFER     8
#define CMD_GET_CONDITION     9
#define CMD_GET_MEMORY_INFO   10
#define CMD_BLOCK_READ        11
#define CMD_BLOCK_WRITE       12
#define CMD_GET_LAST_ERROR    13
#define CMD_SET_CONDITION     14

/* Negative responses (-2, -3, -5 as signed bytes) */
#define RESP_FUNC_UNSUPPORTED 0xFE
#define RESP_UNKNOWN_COMMAND  0xFD
#define RESP_FILE_ERROR       0xFB

/* ---- Function codes (numeric form; written big-endian into the memory image) ---- */
#define FUNC_CONTROLLER   0x00000001u
#define FUNC_MEMORY_CARD  0x00000002u
#define FUNC_LCD          0x00000004u
#define FUNC_CLOCK        0x00000008u
#define FUNC_VIBRATION    0x00000100u

/* ---- File error codes carried in a FILE_ERROR response ---- */
#define FILEERR_INVALID_PARTITION     0x00000001u
#define FILEERR_PHASE_ERROR           0x00000002u
#define FILEERR_INVALID_BLOCK         0x00000004u
#define FILEERR_WRITE_ERROR           0x00000008u
#define FILEERR_INVALID_WRITE_LENGTH  0x00000010u
#define FILEERR_BAD_CRC               0x00000020u

#define DEVICE_INFO_WORDS   28   /* 112 bytes */
#define ALL_INFO_WORDS      48   /* the 112 bytes above, then 40 bytes "extended" and 40 bytes "free" */

/*
 * The VMU's ALLINFO "extended" text. openMenu (and the VM2-style devices it supports) sends each game's product ID to the
 * memory card, but only to one whose extended text starts with one of four names it knows: "VM2 by Dreamware",
 * "8BITMODS VMUPro ", "USB RP2040 EMU  " or "Pico2Maple USBBT" (openMenu src/openmenu/src/vm2/vm2_api.c). This receiver
 * replaces a Pico2Maple, so it answers as one; openMenu then lists it as "Pico2Maple".
 */
#ifndef MPD_VMU_EXTENDED
#define MPD_VMU_EXTENDED    "Pico2Maple USBBT Second Swirl"
#endif
/* Build option MPD_VMU_BIOS_STRING: answer with the real VMU BIOS text instead (as Flycast does). For testing games that
 * may check it; openMenu then no longer recognises the receiver, so per-game VMU folders stop working in that build. */
#ifdef MPD_VMU_BIOS_STRING
#define MPD_VMU_BIOS_TEXT   "Version 1.005,1999/04/15,315-6208-03,SEGA Visual Memory System BIOS Produced by "
#endif
/* The controller's ALLINFO text (80 bytes, as a real controller and Flycast answer) */
#define MPD_PAD_EXTENDED    "Version 1.010,1998/09/28,315-6211-AB   ,Analog Module : The 4th Edition.5/8  +DF"
#ifndef MPD_VMU_FREE
#define MPD_VMU_FREE        "Second Swirl receiver"
#endif

/* ---------------------------------------------------------------- helpers */

static inline void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static inline uint32_t get_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static inline void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}

static inline void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* Text in a fixed-size field, filled up with spaces */
MPD_RAM_FUNC static void fill_padded(uint8_t *dst, size_t n, const char *s)
{
    memset(dst, 0x20, n);
    size_t l = strlen(s);
    memcpy(dst, s, l < n ? l : n);
}

/* ---------------------------------------------------------------- device info */

typedef struct {
    uint32_t func;
    uint32_t fd[3];
    const char *name;
    uint16_t standby;   /* 0.1 mA units */
    uint16_t max;
} dev_info_t;

#define LICENSE_STR "Produced By or Under License From SEGA ENTERPRISES,LTD."

/*
 * VMU: function type and function-definition blocks are the exact device ID bytes from the Sega VMU
 * specification section 3.1 (00 00 00 0E | 7E 7E 3F 40 | 00 05 10 00 | 00 0F 41 00). Power values
 * are the spec's 12.4 mA / 13 mA.
 */
static const dev_info_t VMU_INFO = {
    .func = FUNC_LCD | FUNC_CLOCK | FUNC_MEMORY_CARD,
    .fd = { 0x7E7E3F40u, 0x00051000u, 0x000F4100u },
    .name = "Visual Memory",
    .standby = 0x007C,
    .max = 0x0082,
};

/*
 * Standard Dreamcast controller. TODO(verify): these values are the commonly seen ones; confirm them
 * against a DEVICE_INFO capture from your real controller (the host firmware already parses it).
 */
static const dev_info_t PAD_INFO = {
    .func = FUNC_CONTROLLER,
    .fd = { 0x000F06FEu, 0, 0 },
    .name = "Dreamcast Controller",
    .standby = 0x01AE,
    .max = 0x01F4,
};

/*
 * Puru Puru (Jump) Pack: as Flycast's maple_sega_purupuru (and the same bytes Pico2Maple sends): function 0x100,
 * definition 01 01 00 00 (one motor), 20 mA standby / 160 mA max.
 */
static const dev_info_t PURU_INFO = {
    .func = FUNC_VIBRATION,
    .fd = { 0x01010000u, 0, 0 },
    .name = "Puru Puru Pack",
    .standby = 0x00C8,
    .max = 0x0640,
};
#define MPD_PURU_EXTENDED   "Version 1.000,1998/11/10,315-6211-AH   ,Vibration Motor:1,Fm:4 - 30Hz,Pow:7     "

MPD_RAM_FUNC static void build_device_info(uint8_t *img, const dev_info_t *i)
{
    put_be32(img + 0, i->func);
    put_be32(img + 4, i->fd[0]);
    put_be32(img + 8, i->fd[1]);
    put_be32(img + 12, i->fd[2]);
    img[16] = 0xFF;                         /* area code: all regions */
    img[17] = 0x00;                         /* connector direction */
    fill_padded(img + 18, 30, i->name);
    fill_padded(img + 48, 60, LICENSE_STR);
    put_le16(img + 108, i->standby);
    put_le16(img + 110, i->max);
}

/* ---------------------------------------------------------------- replies */

/* Send d->tx.payload (already filled in, `words` long) back to whoever asked */
MPD_RAM_FUNC static size_t reply(mpd_t *d, uint8_t sender, uint8_t command, uint8_t words, uint8_t *out, size_t cap)
{
    d->tx.command = command;
    d->tx.dst = d->rx.src;
    d->tx.src = sender;
    d->tx.words = words;
    return mw_encode(&d->tx, out, cap);
}

MPD_RAM_FUNC static size_t reply_ack(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    return reply(d, sender, CMD_ACK, 0, out, cap);
}

/* Remember a command we had no answer for, for the log */
MPD_RAM_FUNC static void log_miss(mpd_t *d)
{
    uint32_t n = d->miss_count;
    unsigned i = n % MPD_MISS_LOG;
    d->miss[i].slot = d->rx.dst & ADDR_SLOT_MASK;
    d->miss[i].command = d->rx.command;
    d->miss[i].words = d->rx.words;
    d->miss[i].func = d->rx.words ? get_be32(d->rx.payload) : 0;
    d->miss_count = n + 1;
}

MPD_RAM_FUNC static size_t reply_unsupported(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    log_miss(d);
    return reply(d, sender, RESP_FUNC_UNSUPPORTED, 0, out, cap);
}

MPD_RAM_FUNC static size_t reply_unknown(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    log_miss(d);
    return reply(d, sender, RESP_UNKNOWN_COMMAND, 0, out, cap);
}

MPD_RAM_FUNC static size_t reply_file_error(mpd_t *d, uint8_t sender, uint32_t code, uint8_t *out, size_t cap)
{
    d->last_error = code;
    d->stats.file_errors++;
    if (code == FILEERR_PHASE_ERROR)
        d->stats.phase_errors++;
    put_be32(d->tx.payload, code);
    return reply(d, sender, RESP_FILE_ERROR, 1, out, cap);
}

/* ---------------------------------------------------------------- main peripheral (controller) */

MPD_RAM_FUNC static size_t handle_main(mpd_t *d, uint8_t port, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;
    /* The main peripheral's sender address advertises which sub-peripherals are attached */
    uint8_t sender = (uint8_t)(port | ADDR_MAIN);
    uint8_t hidden = d->subs_hidden;
    if (hidden)
    {
        if (rx->command == CMD_GET_CONDITION || rx->command == CMD_DEVICE_INFO || rx->command == CMD_ALL_INFO)
            d->subs_hidden = (uint8_t)(hidden - 1);     /* the console has seen them gone once more */
    }
    else
        sender |= (uint8_t)((d->vmu_present ? ADDR_SUB1 : 0) | (d->rumble_present ? ADDR_SUB2 : 0));

    switch (rx->command)
    {
        case CMD_DEVICE_INFO:
            build_device_info(d->tx.payload, &PAD_INFO);
            return reply(d, sender, CMD_DEVICE_INFO_RESP, DEVICE_INFO_WORDS, out, cap);

        case CMD_ALL_INFO:
            /* Windows CE games enumerate with ALLINFO; a real controller answers it (text as Flycast's controller) */
            build_device_info(d->tx.payload, &PAD_INFO);
            fill_padded(d->tx.payload + 112, 80, MPD_PAD_EXTENDED);
            return reply(d, sender, CMD_ALL_INFO_RESP, ALL_INFO_WORDS, out, cap);

        case CMD_GET_CONDITION:
        {
            if (rx->words < 1)
                return reply_unknown(d, sender, out, cap);
            if (get_be32(rx->payload) != FUNC_CONTROLLER)
                return reply_unsupported(d, sender, out, cap);

            if (d->cb.get_pad)
            {
                mpd_pad_t fresh;
                d->cb.get_pad(d->cb.ctx, &fresh);
                mpd_set_pad(d, &fresh);
            }
            uint32_t w0 = d->pad_w0;
            uint32_t w1 = d->pad_w1;
            put_be32(d->tx.payload, FUNC_CONTROLLER);
            put_le32(d->tx.payload + 4, w0);    /* buttons(LE16), trig_r, trig_l */
            put_le32(d->tx.payload + 8, w1);    /* joy_x, joy_y, joy_x2, joy_y2 */
            return reply(d, sender, CMD_DATA_TRANSFER, 3, out, cap);
        }

        case CMD_RESET_DEVICE:
        case CMD_SHUTDOWN_DEVICE:
            return reply_ack(d, sender, out, cap);

        case CMD_SET_CONDITION:
            return reply_unsupported(d, sender, out, cap);  /* no rumble pack emulated here */

        default:
            if (d->cb.vendor_cmd && d->cb.vendor_cmd(d->cb.ctx, ADDR_MAIN, rx->command, rx->payload, rx->words))
                return reply_ack(d, sender, out, cap);
            return reply_unknown(d, sender, out, cap);
    }
}

/* ---------------------------------------------------------------- VMU (sub-peripheral 1) */

/* A VMU address word: partition (always 0), phase (which quarter of the block), block number */
MPD_RAM_FUNC static void split_addr(uint32_t addr, unsigned *part, unsigned *phase, unsigned *block)
{
    *part  = addr >> 24;
    *phase = (addr >> 16) & 0xFF;
    *block = addr & 0xFFFF;
}

MPD_RAM_FUNC static size_t vmu_get_memory_info(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;
    if (rx->words < 1)
        return reply_unknown(d, sender, out, cap);
    if (get_be32(rx->payload) == FUNC_LCD)
    {
        /* LCD media info (asked for by Windows CE games when they set up the VMU screen): 48 x 32 dots, 1 colour,
         * no contrast levels. A real VMU and Flycast send func + 2F 1F 10 02. */
        if (rx->words >= 2 && get_be32(rx->payload + 4) != 0)
            return reply_unknown(d, sender, out, cap);
        uint8_t *q = d->tx.payload;
        put_be32(q, FUNC_LCD);
        q[4] = 47;                              /* X dots - 1 */
        q[5] = 31;                              /* Y dots - 1 */
        q[6] = (1u << 4) | 0u;                  /* 1 colour (monochrome), 0 contrast levels */
        q[7] = 2;
        return reply(d, sender, CMD_DATA_TRANSFER, 2, out, cap);
    }
    if (get_be32(rx->payload) != FUNC_MEMORY_CARD)
        return reply_unsupported(d, sender, out, cap);

    unsigned part = rx->words >= 2 ? (get_be32(rx->payload + 4) >> 24) : 0;
    if (part != 0)
        return reply_file_error(d, sender, FILEERR_INVALID_PARTITION, out, cap);

    /* Standard VMU file-system layout: root block 255, FAT 254 (1 block), directory 253 (13 blocks),
     * 200 user blocks. Offsets are in the memory image; multi-byte fields are little-endian. */
    uint8_t *p = d->tx.payload;
    memset(p, 0, 28);
    put_be32(p + 0, FUNC_MEMORY_CARD);
    put_le16(p + 4, MPD_VMU_BLOCK_COUNT - 1);   /* total size: number of the last block (255) */
    put_le16(p + 6, 0);                         /* partition number */
    put_le16(p + 8, 255);                       /* system (root) block */
    put_le16(p + 10, 254);                      /* FAT block */
    put_le16(p + 12, 1);                        /* FAT size in blocks */
    put_le16(p + 14, 253);                      /* file information (directory) block */
    put_le16(p + 16, 13);                       /* file information size in blocks */
    p[18] = 0;                                  /* volume icon */
    p[19] = 0;
    put_le16(p + 20, 200);                      /* save area block */
    put_le16(p + 22, 31);                       /* as a real VMU reports (00C8 001F); MaplePad sends the same */
    put_le32(p + 24, 0);                        /* reserved */

    /* A formatted card answers with its own root block's layout (bytes 0x40-0x57), as a real VMU and Flycast do:
     * the same numbers as above, plus the 00 00 80 00 at 0x54 that the fixed answer leaves at zero. */
    const uint8_t *root = d->vmu + (size_t)(MPD_VMU_BLOCK_COUNT - 1) * MPD_VMU_BLOCK_SIZE;
    if (root[0x40] == 0xFF && root[0x41] == 0x00)
        memcpy(p + 4, root + 0x40, 24);
    return reply(d, sender, CMD_DATA_TRANSFER, 7, out, cap);
}

MPD_RAM_FUNC static size_t vmu_block_read(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;
    if (rx->words < 2)
        return reply_unknown(d, sender, out, cap);

    uint32_t func = get_be32(rx->payload);
    uint32_t addr = get_be32(rx->payload + 4);

    if (func == FUNC_MEMORY_CARD)
    {
        unsigned part, phase, block;
        split_addr(addr, &part, &phase, &block);
        if (part != 0)
            return reply_file_error(d, sender, FILEERR_INVALID_PARTITION, out, cap);
        if (phase != 0)                         /* reads are a single 512-byte phase */
            return reply_file_error(d, sender, FILEERR_PHASE_ERROR, out, cap);
        if (block >= MPD_VMU_BLOCK_COUNT)
            return reply_file_error(d, sender, FILEERR_INVALID_BLOCK, out, cap);

        put_be32(d->tx.payload, FUNC_MEMORY_CARD);
        put_be32(d->tx.payload + 4, addr);
        memcpy(d->tx.payload + 8, d->vmu + (size_t)block * MPD_VMU_BLOCK_SIZE, MPD_VMU_BLOCK_SIZE);
        d->stats.blocks_read++;
        return reply(d, sender, CMD_DATA_TRANSFER, 2 + MPD_VMU_BLOCK_SIZE / 4, out, cap);
    }

    if (func == FUNC_CLOCK)
    {
        /* func, then the 8 time bytes (no location word), as Flycast answers games including Windows CE ones */
        put_be32(d->tx.payload, FUNC_CLOCK);
        memcpy(d->tx.payload + 4, d->clock, 8);
        return reply(d, sender, CMD_DATA_TRANSFER, 3, out, cap);
    }

    if (func == FUNC_LCD)
    {
        /* the LCD image back: func, location, 192 bytes */
        put_be32(d->tx.payload, FUNC_LCD);
        put_be32(d->tx.payload + 4, addr);
        memcpy(d->tx.payload + 8, d->lcd, MPD_LCD_BYTES);
        return reply(d, sender, CMD_DATA_TRANSFER, 2 + MPD_LCD_BYTES / 4, out, cap);
    }

    return reply_unsupported(d, sender, out, cap);
}

/* All four quarters of a block are here: copy it into the VMU image in one go. The callbacks around it let core 1 copy the
 * image safely at the same time (vmu_store.h). */
MPD_RAM_FUNC static void commit_block(mpd_t *d)
{
    if (d->cb.commit_begin)
        d->cb.commit_begin(d->cb.ctx, d->wr_block);
    memcpy(d->vmu + (size_t)d->wr_block * MPD_VMU_BLOCK_SIZE, d->wr_stage, MPD_VMU_BLOCK_SIZE);
    d->stats.blocks_written++;
    d->wr_last_done = d->wr_block;
    d->wr_active = false;
    if (d->cb.block_committed)
        d->cb.block_committed(d->cb.ctx, d->wr_block);
}

/* A block (512 bytes) arrives as four writes of 128, "phases" 0 to 3, each acknowledged. They are gathered in wr_stage, so a
 * write that breaks off never leaves half a block. The console repeats a phase when it misses our answer; that is accepted. */
MPD_RAM_FUNC static size_t vmu_write_memory(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;

    if (rx->words != 2 + MPD_VMU_PHASE_BYTES / 4)
        return reply_file_error(d, sender, FILEERR_INVALID_WRITE_LENGTH, out, cap);

    unsigned part, phase, block;
    split_addr(get_be32(rx->payload + 4), &part, &phase, &block);

    if (part != 0)
        return reply_file_error(d, sender, FILEERR_INVALID_PARTITION, out, cap);
    if (block >= MPD_VMU_BLOCK_COUNT)
        return reply_file_error(d, sender, FILEERR_INVALID_BLOCK, out, cap);
    if (phase >= MPD_VMU_WRITE_PHASES)
        return reply_file_error(d, sender, FILEERR_PHASE_ERROR, out, cap);

    const uint8_t *data = rx->payload + 8;

    if (phase == 0)
    {
        /* A block write always starts at phase 0; restarting discards any half-finished write */
        d->wr_active = true;
        d->wr_block = (uint16_t)block;
        d->wr_next_phase = 0;
    }
    else if (!d->wr_active)
    {
        /* Host re-sent the final phase because it missed our ACK: accept it again */
        if (phase == MPD_VMU_WRITE_PHASES - 1 && d->wr_last_done == (int32_t)block)
        {
            memcpy(d->wr_stage + phase * MPD_VMU_PHASE_BYTES, data, MPD_VMU_PHASE_BYTES);
            d->wr_block = (uint16_t)block;
            commit_block(d);
            return reply_ack(d, sender, out, cap);
        }
        d->wr_active = false;
        return reply_file_error(d, sender, FILEERR_PHASE_ERROR, out, cap);
    }
    else if (block != d->wr_block)
    {
        d->wr_active = false;
        return reply_file_error(d, sender, FILEERR_PHASE_ERROR, out, cap);
    }
    else if (phase == (unsigned)d->wr_next_phase - 1u)
    {
        /* Duplicate of the phase we just accepted: overwrite and ACK again without advancing */
        memcpy(d->wr_stage + phase * MPD_VMU_PHASE_BYTES, data, MPD_VMU_PHASE_BYTES);
        return reply_ack(d, sender, out, cap);
    }
    else if (phase != d->wr_next_phase)
    {
        d->wr_active = false;
        return reply_file_error(d, sender, FILEERR_PHASE_ERROR, out, cap);
    }

    memcpy(d->wr_stage + phase * MPD_VMU_PHASE_BYTES, data, MPD_VMU_PHASE_BYTES);
    d->wr_next_phase = (uint8_t)(phase + 1);

    if (d->wr_next_phase == MPD_VMU_WRITE_PHASES)
        commit_block(d);

    return reply_ack(d, sender, out, cap);
}

MPD_RAM_FUNC static size_t vmu_block_write(mpd_t *d, uint8_t sender, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;
    if (rx->words < 2)
        return reply_unknown(d, sender, out, cap);

    uint32_t func = get_be32(rx->payload);

    if (func == FUNC_MEMORY_CARD)
        return vmu_write_memory(d, sender, out, cap);

    if (func == FUNC_LCD)
    {
        if (rx->words != 2 + MPD_LCD_BYTES / 4)
            return reply_file_error(d, sender, FILEERR_INVALID_WRITE_LENGTH, out, cap);
        d->stats.lcd_writes++;
        memcpy(d->lcd, rx->payload + 8, MPD_LCD_BYTES);
        if (d->cb.lcd_write)
            d->cb.lcd_write(d->cb.ctx, rx->payload + 8);
        return reply_ack(d, sender, out, cap);
    }

    if (func == FUNC_CLOCK)
    {
        /* func, location word, 8 time bytes (Flycast checks the same) */
        if (rx->words != 2 + 8 / 4)
            return reply_file_error(d, sender, FILEERR_INVALID_WRITE_LENGTH, out, cap);
        memcpy(d->clock, rx->payload + 8, 8);
        return reply_ack(d, sender, out, cap);
    }

    return reply_unsupported(d, sender, out, cap);
}

MPD_RAM_FUNC static size_t handle_vmu(mpd_t *d, uint8_t port, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;
    uint8_t sender = (uint8_t)(port | ADDR_SUB1);

    switch (rx->command)
    {
        case CMD_DEVICE_INFO:
            build_device_info(d->tx.payload, &VMU_INFO);
            return reply(d, sender, CMD_DEVICE_INFO_RESP, DEVICE_INFO_WORDS, out, cap);

        case CMD_ALL_INFO:
            build_device_info(d->tx.payload, &VMU_INFO);
#ifdef MPD_VMU_BIOS_TEXT
            fill_padded(d->tx.payload + 112, 80, MPD_VMU_BIOS_TEXT);
#else
            fill_padded(d->tx.payload + 112, 40, MPD_VMU_EXTENDED);
            fill_padded(d->tx.payload + 152, 40, MPD_VMU_FREE);
#endif
            return reply(d, sender, CMD_ALL_INFO_RESP, ALL_INFO_WORDS, out, cap);

        case CMD_GET_MEMORY_INFO:
            return vmu_get_memory_info(d, sender, out, cap);

        case CMD_BLOCK_READ:
            return vmu_block_read(d, sender, out, cap);

        case CMD_BLOCK_WRITE:
            return vmu_block_write(d, sender, out, cap);

        case CMD_GET_LAST_ERROR:
            /* Always "OK", as Flycast's VMU (which Windows CE games work with). A failed write has already been answered
             * with FILE_ERROR; reporting it a second time here made Windows CE treat the card as faulty. */
            d->last_error = 0;
            return reply_ack(d, sender, out, cap);

        case CMD_SET_CONDITION:
            /* The VMU buzzer is driven through the clock function */
            if (rx->words >= 2 && get_be32(rx->payload) == FUNC_CLOCK)
            {
                if (d->cb.beep)
                    d->cb.beep(d->cb.ctx, rx->payload + 4);
                return reply_ack(d, sender, out, cap);
            }
            return reply_unsupported(d, sender, out, cap);

        case CMD_GET_CONDITION:
            return reply_unsupported(d, sender, out, cap);

        case CMD_RESET_DEVICE:
        case CMD_SHUTDOWN_DEVICE:
            d->wr_active = false;
            d->last_error = 0;
            return reply_ack(d, sender, out, cap);

        default:
            if (d->cb.vendor_cmd && d->cb.vendor_cmd(d->cb.ctx, ADDR_SUB1, rx->command, rx->payload, rx->words))
                return reply_ack(d, sender, out, cap);
            return reply_unknown(d, sender, out, cap);
    }
}

/* ---------------------------------------------------------------- Puru Puru Pack (sub-peripheral 2) */

static inline uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Flycast's reading of the vibration setting (maple_sega_purupuru, MDCF_SetCondition): power = (positive + negative
 * power) / 7, and how long it lasts from the frequency and the "inclination" (fade) or the auto-stop time. */
MPD_RAM_FUNC void mpd_vibration_decode(uint32_t vibset, uint8_t auto_stop, uint8_t *strength, uint16_t *duration_ms)
{
    unsigned pow_pos = (vibset >> 8) & 7, pow_neg = (vibset >> 12) & 7;
    unsigned freq = (vibset >> 16) & 0xFF;
    int inc = (int)((vibset >> 24) & 0xFF);
    if (vibset & 0x8000)
        inc = -inc;                         /* INH: fading in */
    else if (!(vibset & 0x0800))
        inc = 0;                            /* no EXH either: steady */
    bool cnt = vibset & 1;                  /* continuous */
    unsigned ast_ms = (unsigned)auto_stop * 250u + 250u;

    unsigned sum = pow_pos + pow_neg;
    *strength = (uint8_t)(sum >= 7 ? 255 : (sum * 255u + 3) / 7u);

    unsigned ms;
    if (freq > 0 && (!cnt || inc))
    {
        unsigned pmax = pow_pos > pow_neg ? pow_pos : pow_neg;
        unsigned k = inc ? (unsigned)(inc < 0 ? -inc : inc) * pmax : 1u;
        ms = 1000u * k / freq;
        if (ms > ast_ms)
            ms = ast_ms;
    }
    else
        ms = ast_ms;
    if (*strength == 0)
        ms = 0;
    *duration_ms = (uint16_t)(ms > 0xFFFF ? 0xFFFF : ms);
}

MPD_RAM_FUNC static size_t handle_rumble(mpd_t *d, uint8_t port, uint8_t *out, size_t cap)
{
    const mw_frame_t *rx = &d->rx;
    uint8_t sender = (uint8_t)(port | ADDR_SUB2);
    uint8_t *q = d->tx.payload;

    switch (rx->command)
    {
        case CMD_DEVICE_INFO:
            build_device_info(q, &PURU_INFO);
            return reply(d, sender, CMD_DEVICE_INFO_RESP, DEVICE_INFO_WORDS, out, cap);

        case CMD_ALL_INFO:
            build_device_info(q, &PURU_INFO);
            fill_padded(q + 112, 80, MPD_PURU_EXTENDED);
            return reply(d, sender, CMD_ALL_INFO_RESP, ALL_INFO_WORDS, out, cap);

        case CMD_GET_CONDITION:             /* the last setting */
            put_be32(q, FUNC_VIBRATION);
            put_le32(q + 4, d->vibset);
            return reply(d, sender, CMD_DATA_TRANSFER, 2, out, cap);

        case CMD_GET_MEMORY_INFO:           /* the motor's specification, as Flycast and Pico2Maple send it */
            put_be32(q, FUNC_VIBRATION);
            put_le32(q + 4, 0x3B07E010u);
            return reply(d, sender, CMD_DATA_TRANSFER, 2, out, cap);

        case CMD_BLOCK_READ:                /* the auto-stop setting */
            put_be32(q, FUNC_VIBRATION);
            put_le32(q + 4, 0);
            put_le16(q + 8, 2);
            put_le16(q + 10, d->auto_stop);
            return reply(d, sender, CMD_DATA_TRANSFER, 3, out, cap);

        case CMD_BLOCK_WRITE:               /* new auto-stop time */
            if (rx->words >= 3)
                d->auto_stop = rx->payload[10];
            return reply_ack(d, sender, out, cap);

        case CMD_SET_CONDITION:
            if (rx->words >= 2 && get_be32(rx->payload) == FUNC_VIBRATION)
            {
                d->vibset = get_le32(rx->payload + 4);
                if (d->cb.vibrate)
                {
                    uint8_t strength; uint16_t ms;
                    mpd_vibration_decode(d->vibset, d->auto_stop, &strength, &ms);
                    d->cb.vibrate(d->cb.ctx, strength, ms);
                }
                return reply_ack(d, sender, out, cap);
            }
            return reply_unsupported(d, sender, out, cap);

        case CMD_RESET_DEVICE:
        case CMD_SHUTDOWN_DEVICE:
            d->vibset = 0;
            if (d->cb.vibrate)
                d->cb.vibrate(d->cb.ctx, 0, 0);
            return reply_ack(d, sender, out, cap);

        default:
            return reply_unknown(d, sender, out, cap);
    }
}

MPD_RAM_FUNC void mpd_set_rumble_present(mpd_t *d, bool present)
{
    d->rumble_present = present;
}

MPD_RAM_FUNC void mpd_replug_subs(mpd_t *d, uint8_t polls)
{
    if (polls == 0)
        polls = 1;
    d->wr_active = false;                       /* a pulled VMU loses a half-done write, as a real one does */
    d->subs_hidden = polls;
    d->replugs++;
}

/* ---------------------------------------------------------------- public API */

MPD_RAM_FUNC mpd_pad_t mpd_pad_neutral(void)
{
    mpd_pad_t p = { .buttons = 0xFFFF, .trig_r = 0, .trig_l = 0,
                    .joy_x = 128, .joy_y = 128, .joy_x2 = 128, .joy_y2 = 128 };
    return p;
}

MPD_RAM_FUNC void mpd_set_pad(mpd_t *d, const mpd_pad_t *pad)
{
    d->pad_w0 = (uint32_t)pad->buttons | ((uint32_t)pad->trig_r << 16) | ((uint32_t)pad->trig_l << 24);
    d->pad_w1 = (uint32_t)pad->joy_x | ((uint32_t)pad->joy_y << 8) |
                ((uint32_t)pad->joy_x2 << 16) | ((uint32_t)pad->joy_y2 << 24);
}

MPD_RAM_FUNC void mpd_init(mpd_t *d, uint8_t *vmu_image, const mpd_callbacks_t *cb)
{
    memset(d, 0, sizeof(*d));
    if (cb)
        d->cb = *cb;
    d->vmu = vmu_image;
    d->vmu_present = true;
    d->auto_stop = 19;                          /* 5 s, as Flycast */
    d->wr_last_done = -1;
    /* Until the console sets the clock: 2000-01-01 00:00:00, a Saturday (year little-endian, month, day, h, m, s, weekday) */
    static const uint8_t k_clock_default[8] = { 0xD0, 0x07, 1, 1, 0, 0, 0, 6 };
    memcpy(d->clock, k_clock_default, sizeof(k_clock_default));
    mpd_pad_t neutral = mpd_pad_neutral();
    mpd_set_pad(d, &neutral);
}

MPD_RAM_FUNC void mpd_set_vmu_present(mpd_t *d, bool present)
{
    d->vmu_present = present;
    if (!present)
        d->wr_active = false;
}

/* Remember every frame (but the constant controller polls), for the log */
MPD_RAM_FUNC static void trace(mpd_t *d, uint8_t reply)
{
    const mw_frame_t *rx = &d->rx;
    if (rx->command == CMD_GET_CONDITION && (rx->dst & ADDR_SLOT_MASK) == ADDR_MAIN)
        return;                                 /* the 60-a-second controller poll would drown everything else */
    uint32_t n = d->trace_count;
    unsigned i = n % MPD_TRACE_LOG;
    d->trace[i].dst = rx->dst;
    d->trace[i].command = rx->command;
    d->trace[i].words = rx->words;
    d->trace[i].reply = reply;
    d->trace[i].w0 = rx->words >= 1 ? get_be32(rx->payload) : 0;
    d->trace[i].w1 = rx->words >= 2 ? get_be32(rx->payload + 4) : 0;
    d->trace_count = n + 1;
}

bool mpd_trace_get(const mpd_t *d, uint32_t n, uint8_t *dst, uint8_t *command, uint8_t *words, uint8_t *reply,
                   uint32_t *w0, uint32_t *w1)
{
    uint32_t count = d->trace_count;
    if (n >= count || count - n > MPD_TRACE_LOG)
        return false;
    unsigned i = n % MPD_TRACE_LOG;
    *dst = d->trace[i].dst; *command = d->trace[i].command; *words = d->trace[i].words; *reply = d->trace[i].reply;
    *w0 = d->trace[i].w0; *w1 = d->trace[i].w1;
    return true;
}

MPD_RAM_FUNC size_t mpd_handle_frame(mpd_t *d, const uint8_t *wire, size_t wire_len, uint8_t *out, size_t out_cap)
{
    mw_status_t st = mw_decode(wire, wire_len, &d->rx);
    if (st == MW_ERR_CRC)
    {
        d->stats.crc_errors++;
        return 0;
    }
    if (st != MW_OK)
    {
        d->stats.framing_errors++;
        return 0;
    }

    uint8_t port = d->rx.dst & ADDR_PORT_MASK;
    uint8_t slot = d->rx.dst & ADDR_SLOT_MASK;
    size_t n;

    if (slot == ADDR_MAIN)
    {
        d->cmd_seen[0][d->rx.command < 15 ? d->rx.command : 15]++;
        n = handle_main(d, port, out, out_cap);
    }
    else if (slot == ADDR_SUB1 && d->vmu_present && !d->subs_hidden)
    {
        d->cmd_seen[1][d->rx.command < 15 ? d->rx.command : 15]++;
        n = handle_vmu(d, port, out, out_cap);
    }
    else if (slot == ADDR_SUB2 && d->rumble_present && !d->subs_hidden)
        n = handle_rumble(d, port, out, out_cap);
    else
    {
        d->ignored_last_dst = d->rx.dst;
        d->ignored_last_cmd = d->rx.command;
        /* Not for us (or a frame from another device that we can see on the shared bus) */
        d->stats.frames_ignored++;
        trace(d, 0);
        return 0;
    }

    if (n)
        d->stats.frames_handled++;
    trace(d, n ? d->tx.command : 0);
    return n;
}

bool mpd_miss_get(const mpd_t *d, uint32_t n, uint8_t *slot, uint8_t *command, uint8_t *words, uint32_t *func)
{
    uint32_t count = d->miss_count;
    if (n >= count || count - n > MPD_MISS_LOG)
        return false;
    unsigned i = n % MPD_MISS_LOG;
    *slot = d->miss[i].slot; *command = d->miss[i].command; *words = d->miss[i].words; *func = d->miss[i].func;
    return true;
}
