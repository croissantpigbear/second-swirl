/**
 * dw_bt_tlv.h
 *
 * Small values kept in flash across power-offs (see dw_bt_tlv.c)
 *
 * Copyright (c) 2024 Colin Luoma
 */

#ifndef DREAMWAVE_DW_BT_TLV_H
#define DREAMWAVE_DW_BT_TLV_H

#include <stdint.h>

/** What can be stored. The number is the key in flash: don't renumber, or a saved value is no longer found. */
typedef enum {
    DW_TLV_TAG_NONE,
    DW_TLV_TAG_LAST_CONNECTED_BTADDR
} dw_bt_tlv_tag_t;

/** Call once, before anything else here. */
void dw_bt_tlv_init();
/** Returns the size read, 0 if there is none. */
int dw_bt_tlv_get_tag(dw_bt_tlv_tag_t tag, uint8_t * buf);
/** Returns 0 on success. */
int dw_bt_tlv_set_tag(dw_bt_tlv_tag_t tag, uint8_t * buf);

#endif //DREAMWAVE_DW_BT_TLV_H