/**
 * dw_config.h
 *
 * Settings of the mirror (from Dreamwave): its Bluetooth name and IDs, reconnecting, the screen's mounting.
 *
 * Copyright (c) 2024 Colin Luoma
 */

#ifndef DW_CONFIG_H
#define DW_CONFIG_H

/* The Bluetooth name. The receiver recognises the mirror by it, so change it only together with the receiver. */
#define DW_CONTROLLER_NAME "Second Swirl Mirror"     /* the receiver also accepts the old "Dreamwave..." name */

// VID and PID for HID, currently using Bluekitchen for testing
#define DW_VENDOR_ID 0x048F     //BLUETOOTH_COMPANY_ID_BLUEKITCHEN_GMBH
#define DW_PRODUCT_ID 0x0002
// #define DW_VENDOR_ID 0x045E     //Microsoft
// #define DW_PRODUCT_ID 0x02E0    // Xbox One Bluetooth

/* The private channel to the receiver: its "port number" (PSM), the same as DW_LINK_PSM in link/dw_link_proto.h, and the
 * largest message accepted. */
#define DW_CUSTOM_L2CAP_PSM 0x1003
#define DW_CUSTOM_L2CAP_MTU 1024 // bytes; the largest message really sent is the VMU picture (192)

// The firmware version: set in CMakeLists.txt. The colour screen's top bar shows it until this long after power-on; the OLED
// shows it with the logo for DW_SPLASH_MS.
#ifndef DW_FW_VERSION
#define DW_FW_VERSION "0000.00.00"
#endif
#define DW_VERSION_SHOW_MS 6000
#define DW_SPLASH_MS       3000

// Reconnecting to the receiver after power-on or a lost connection: ATTEMPTS quick tries, the first after DELAY_MS and each
// later one waiting BACKOFF_MS longer, then one try every SLOW_MS for as long as it takes (dw_bt_hid.c)
#define DW_RECONNECT_ATTEMPTS 3
#define DW_RECONNECT_DELAY_MS 0
#define DW_RECONNECT_BACKOFF_MS 2000
#define DW_RECONNECT_SLOW_MS 5000      // after the quick tries: keep trying the known receiver this often

// ST7789 screen: how it is mounted, which also picks the layout (CMake option DW_TFT_ROTATION).
//   1 = landscape, pins on the right (the default)    3 = landscape, pins on the left
//   2 = portrait, pins at the top                     0 = portrait, pins at the bottom
#ifndef DW_TFT_ROTATION
#define DW_TFT_ROTATION 1
#endif

#endif //DW_CONFIG_H
