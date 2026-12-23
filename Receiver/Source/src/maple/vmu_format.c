/**
 * vmu_format.c: see vmu_format.h.
 */

#include "vmu_format.h"
#include <string.h>

static void le16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

void vmu_format(uint8_t *image)
{
    memset(image, 0xFF, VMU_FMT_IMAGE_SIZE);                                     /* erased, as on a real VMU's flash */

    /* directory, FAT and root: start from zero */
    const unsigned dir_lo = VMU_FMT_DIR_BLOCK - VMU_FMT_DIR_BLOCKS + 1;          /* 241 */
    memset(image + dir_lo * VMU_FMT_BLOCK_SIZE, 0x00, (256 - dir_lo) * VMU_FMT_BLOCK_SIZE);

    /* root block */
    uint8_t *r = image + VMU_FMT_ROOT_BLOCK * VMU_FMT_BLOCK_SIZE;
    memset(r, 0x55, 16);                                                         /* "formatted" */
    r[0x10] = 0;                                                                 /* no custom colour for the VMS */
    static const uint8_t date[8] = { 0x20, 0x26, 0x01, 0x01, 0x00, 0x00, 0x00, 0x03 };  /* BCD 2026-01-01 00:00:00, Thu */
    memcpy(r + 0x30, date, sizeof(date));
    le16(r + 0x40, 255);                                                         /* last block number */
    le16(r + 0x42, 0);                                                           /* partition */
    le16(r + 0x44, VMU_FMT_ROOT_BLOCK);
    le16(r + 0x46, VMU_FMT_FAT_BLOCK);
    le16(r + 0x48, 1);                                                           /* FAT size in blocks */
    le16(r + 0x4A, VMU_FMT_DIR_BLOCK);
    le16(r + 0x4C, VMU_FMT_DIR_BLOCKS);
    le16(r + 0x4E, 0);                                                           /* icon shape */
    le16(r + 0x50, VMU_FMT_USER_BLOCKS);
    le16(r + 0x52, 31);                                                          /* as on a real VMU and in GET_MEDIA_INFO */
    r[0x54] = 0x00; r[0x55] = 0x00; r[0x56] = 0x80; r[0x57] = 0x00;              /* as MaplePad's root block */

    /* FAT: everything free, then the system blocks allocated */
    uint8_t *fat = image + VMU_FMT_FAT_BLOCK * VMU_FMT_BLOCK_SIZE;
    for (unsigned b = 0; b < 256; b++)
        le16(fat + 2 * b, VMU_FMT_FAT_FREE);
    le16(fat + 2 * VMU_FMT_ROOT_BLOCK, VMU_FMT_FAT_EOF);
    le16(fat + 2 * VMU_FMT_FAT_BLOCK, VMU_FMT_FAT_EOF);
    for (unsigned b = dir_lo + 1; b <= VMU_FMT_DIR_BLOCK; b++)                   /* 253 -> 252 -> ... -> 241 */
        le16(fat + 2 * b, (uint16_t)(b - 1));
    le16(fat + 2 * dir_lo, VMU_FMT_FAT_EOF);
}

bool vmu_is_formatted(const uint8_t *image)
{
    const uint8_t *r = image + VMU_FMT_ROOT_BLOCK * VMU_FMT_BLOCK_SIZE;
    for (int i = 0; i < 16; i++)
        if (r[i] != 0x55)
            return false;
    return true;
}

bool vmu_is_blank(const uint8_t *image)
{
    for (unsigned i = 0; i < VMU_FMT_IMAGE_SIZE; i++)
        if (image[i] != 0xFF)
            return false;
    return true;
}

bool vmu_dir_block_used(const uint8_t *block)
{
    for (unsigned e = 0; e < VMU_FMT_BLOCK_SIZE; e += 32)       /* 32 bytes a file; the first says what it is */
        if (block[e] == 0x33 || block[e] == 0xCC)               /* data, game (0: no file) */
            return true;
    return false;
}

bool vmu_has_saves(const uint8_t *image)
{
    for (unsigned b = VMU_FMT_DIR_BLOCK - VMU_FMT_DIR_BLOCKS + 1; b <= VMU_FMT_DIR_BLOCK; b++)
        if (vmu_dir_block_used(image + b * VMU_FMT_BLOCK_SIZE))
            return true;
    return false;
}
