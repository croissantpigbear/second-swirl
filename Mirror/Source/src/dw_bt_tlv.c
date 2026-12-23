/**
 * dw_bt_tlv.c
 *
 * Remembers small things in flash across power-offs: at present only the receiver's Bluetooth address, so the mirror can
 * reconnect to it at once. It uses BTstack's own "tag, length, value" store, where BTstack also keeps the pairing keys.
 *
 * Copyright (c) 2024 Colin Luoma
 */

#include <stdio.h>
#include <string.h>
#include "bluetooth.h"
#include "btstack_tlv.h"
#include "btstack_tlv_flash_bank.h"
#include "dw_bt_tlv.h"
#include "utils.h"

/* BTstack's flash store: its functions, and the object they work on */
static const btstack_tlv_t* tlv_impl;
static btstack_tlv_flash_bank_t* tlv_context;

void dw_bt_tlv_init()
{
    btstack_tlv_get_instance(&tlv_impl, (void**)&tlv_context);
    if (!tlv_impl || !tlv_context)
    {
        DEBUG_PRINT("No TLV available\r\n");
    }
}

/* Reads a value into `buf` (6 bytes for an address). Returns its size, or 0 if nothing is stored. */
int dw_bt_tlv_get_tag(dw_bt_tlv_tag_t tag, uint8_t * buf)
{
    int r;
    switch (tag)
    {
        case DW_TLV_TAG_LAST_CONNECTED_BTADDR:
            r = tlv_impl->get_tag(tlv_context, DW_TLV_TAG_LAST_CONNECTED_BTADDR, buf, BD_ADDR_LEN);
            break;
        default:
            r = 0;
            break;
    }
    return r;
}

/* Saves a value, unless that same value is stored already: flash wears out with writing, and each write stops both cores for
 * a moment. So it may be called on every connection. */
int dw_bt_tlv_set_tag(dw_bt_tlv_tag_t tag, uint8_t * buf)
{
    // returns 0 on success
    int r;
    switch (tag)
    {
        case DW_TLV_TAG_LAST_CONNECTED_BTADDR:
        {
            bd_addr_t stored;
            if (dw_bt_tlv_get_tag(tag, stored) == BD_ADDR_LEN && memcmp(stored, buf, BD_ADDR_LEN) == 0)
                return 0;
            r = tlv_impl->store_tag(tlv_context, DW_TLV_TAG_LAST_CONNECTED_BTADDR, buf, BD_ADDR_LEN);
            break;
        }
        default:
            r = 0;
            break;
    }
    return r;
}
