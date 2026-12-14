/**
 * maple_wire.h
 *
 * Maple bus frame encode/decode, independent of any hardware.
 *
 * Conventions (matching the host-side code in maple.c):
 *
 *   Wire frame (what the PIO layer produces/consumes):
 *       [0] word_count   payload length in 32-bit words
 *       [1] sender address
 *       [2] recipient address
 *       [3] command
 *       [4 .. 4+4*word_count-1]  payload, each 4-byte word byte-REVERSED vs. the memory image
 *       [last] checksum  XOR of every preceding byte
 *
 *   Payload "memory image": the layout used by the Sega documents, e.g. a VMU function
 *   code is the bytes 00 00 00 0E, and a block address word is [partition, phase, blk_hi, blk_lo].
 *   mw_frame_t.payload always holds the memory image; this file converts to/from the wire.
 */

#ifndef MAPLE_WIRE_H
#define MAPLE_WIRE_H

#include <stdint.h>
#include <stddef.h>

#define MW_HEADER_BYTES       4
#define MW_CRC_BYTES          1
#define MW_MAX_PAYLOAD_WORDS  255
#define MW_MAX_PAYLOAD_BYTES  (MW_MAX_PAYLOAD_WORDS * 4)
#define MW_MAX_FRAME_BYTES    (MW_HEADER_BYTES + MW_MAX_PAYLOAD_BYTES + MW_CRC_BYTES)

typedef enum {
    MW_OK = 0,
    MW_ERR_LENGTH,      // buffer length does not match the frame's word_count
    MW_ERR_CRC,         // checksum mismatch
    MW_ERR_ARG          // bad argument or output buffer too small
} mw_status_t;

typedef struct {
    uint8_t command;
    uint8_t dst;
    uint8_t src;
    uint8_t words;                              // payload length in 32-bit words
    uint8_t payload[MW_MAX_PAYLOAD_BYTES];      // memory image (not byte-reversed)
} mw_frame_t;

/** Total wire bytes (header + payload + checksum) for a payload of `words` words. */
static inline size_t mw_wire_len(uint8_t words)
{
    return MW_HEADER_BYTES + (size_t)words * 4 + MW_CRC_BYTES;
}

/** XOR checksum over `len` bytes. */
uint8_t mw_checksum(const uint8_t *data, size_t len);

/**
 * Decode a complete wire frame (including its checksum byte, as left in rx_buffer by read_maple()).
 * wire_len must equal mw_wire_len(wire[0]).
 */
mw_status_t mw_decode(const uint8_t *wire, size_t wire_len, mw_frame_t *f);

/**
 * Encode a frame to wire bytes, appending the checksum.
 * Returns the number of bytes written, or 0 if `cap` is too small.
 */
size_t mw_encode(const mw_frame_t *f, uint8_t *wire, size_t cap);

#endif // MAPLE_WIRE_H
