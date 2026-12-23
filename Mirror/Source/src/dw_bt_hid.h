/**
 * dw_bt_hid.h
 *
 * The mirror's Bluetooth. To the outside it is a gamepad (HID device) called "Second Swirl Mirror", because that is what the
 * receiver knows how to connect to. Once connected, the receiver opens a second, private channel over the same connection
 * (dw_link.h), and that carries everything the mirror shows.
 *
 * Copyright (c) 2024 Colin Luoma
 */

#ifndef DW_BT_HID_H
#define DW_BT_HID_H

typedef enum {
    DW_BT_STATE_IDLE,               // not connected and not trying at this moment
    DW_BT_STATE_RECONNECTING,       // calling the receiver it knows
    DW_BT_STATE_PAIRING,            // knows no receiver yet: visible, waiting to be found
    DW_BT_STATE_CONNECTED
} dw_bt_connection_state_t;

/**
 * Start Bluetooth. Returns at once; the work is then done from the main loop (async_context_poll).
 */
int dw_bt_init();

/**
 * The state of the connection to the receiver, for the screen
 */
dw_bt_connection_state_t dw_bt_connection_state();

#endif //DW_BT_HID_H
