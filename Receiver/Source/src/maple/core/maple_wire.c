/**
 * maple_wire.c
 *
 * Maple bus frame encode/decode. See maple_wire.h for the conventions.
 */

#include <string.h>
#include "maple_wire.h"
#include "mpd_platform.h"

MPD_RAM_FUNC uint8_t mw_checksum(const uint8_t *data, size_t len)
{
    uint8_t c = 0;
    for (size_t i = 0; i < len; i++)
        c ^= data[i];
    return c;
}

MPD_RAM_FUNC mw_status_t mw_decode(const uint8_t *wire, size_t wire_len, mw_frame_t *f)
{
    if (!wire || !f || wire_len < MW_HEADER_BYTES + MW_CRC_BYTES)
        return MW_ERR_ARG;

    uint8_t words = wire[0];
    if (wire_len != mw_wire_len(words))
        return MW_ERR_LENGTH;

    if (mw_checksum(wire, wire_len - 1) != wire[wire_len - 1])
        return MW_ERR_CRC;

    f->words   = words;
    f->src     = wire[1];
    f->dst     = wire[2];
    f->command = wire[3];

    // Each payload word is byte-reversed on the wire
    const uint8_t *w = wire + MW_HEADER_BYTES;
    for (size_t i = 0; i < (size_t)words; i++)
    {
        f->payload[i * 4 + 0] = w[i * 4 + 3];
        f->payload[i * 4 + 1] = w[i * 4 + 2];
        f->payload[i * 4 + 2] = w[i * 4 + 1];
        f->payload[i * 4 + 3] = w[i * 4 + 0];
    }
    return MW_OK;
}

MPD_RAM_FUNC size_t mw_encode(const mw_frame_t *f, uint8_t *wire, size_t cap)
{
    if (!f || !wire)
        return 0;

    size_t total = mw_wire_len(f->words);
    if (cap < total)
        return 0;

    wire[0] = f->words;
    wire[1] = f->src;
    wire[2] = f->dst;
    wire[3] = f->command;

    uint8_t *w = wire + MW_HEADER_BYTES;
    for (size_t i = 0; i < (size_t)f->words; i++)
    {
        w[i * 4 + 0] = f->payload[i * 4 + 3];
        w[i * 4 + 1] = f->payload[i * 4 + 2];
        w[i * 4 + 2] = f->payload[i * 4 + 1];
        w[i * 4 + 3] = f->payload[i * 4 + 0];
    }

    wire[total - 1] = mw_checksum(wire, total - 1);
    return total;
}
