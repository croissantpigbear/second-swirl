/**
 * vmu_format.h
 *
 * The VMU's file system layout, so a new bank looks like a freshly formatted VMU to the console instead of an unformatted one.
 *
 *   blocks   0..199  user area (200 blocks), free
 *   blocks 200..240  unused by the file system (left erased, 0xFF)
 *   blocks 241..253  directory (13 blocks, chained downwards from 253), empty
 *   block  254       FAT: one little-endian uint16 per block; 0xFFFC free, 0xFFFA end of chain, else the next block
 *   block  255       root block: 16 x 0x55 "formatted" marker, then the layout above
 *
 * Matches the layout in Sega's VMU documentation and MaplePad's format.c, and what the receiver core reports in GET_MEDIA_INFO.
 */

#ifndef VMU_FORMAT_H
#define VMU_FORMAT_H

#include <stdint.h>
#include <stdbool.h>

#define VMU_FMT_IMAGE_SIZE      131072
#define VMU_FMT_BLOCK_SIZE      512
#define VMU_FMT_ROOT_BLOCK      255
#define VMU_FMT_FAT_BLOCK       254
#define VMU_FMT_DIR_BLOCK       253     /* the directory's first (highest) block */
#define VMU_FMT_DIR_BLOCKS      13
#define VMU_FMT_USER_BLOCKS     200
#define VMU_FMT_FAT_FREE        0xFFFCu
#define VMU_FMT_FAT_EOF         0xFFFAu

/** Write an empty, formatted VMU into `image` (all 128 KiB). */
void vmu_format(uint8_t *image);

/** True if the root block carries the "formatted" marker. */
bool vmu_is_formatted(const uint8_t *image);

/** True if every byte is 0xFF: a file written out blank (MapleSyrup's vmu_load() did this for a missing file). */
bool vmu_is_blank(const uint8_t *image);

/** Does this 512-byte block of the directory name any file? */
bool vmu_dir_block_used(const uint8_t *block);
/** Is there any file on this VMU? (A formatted one with nothing saved: no.) */
bool vmu_has_saves(const uint8_t *image);

#endif /* VMU_FORMAT_H */
