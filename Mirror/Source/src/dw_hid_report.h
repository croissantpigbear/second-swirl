/**
 * dw_hid_report.h
 *
 * The Bluetooth HID input report Dreamwave sends, laid out as a standard Android gamepad, which Bluepad32 (and so
 * MapleSyrup-based receivers) read with their Android profile:
 *
 *   X, Y           Dreamcast stick                       0-255, 128 centre
 *   Z, Rz          second stick (centred on a standard pad)
 *   Brake          L trigger                             0-1023
 *   Accelerator    R trigger                             0-1023
 *   Hat switch     D-pad                                 0 = up, clockwise to 7 = up-left, 8 = released
 *   Buttons 1-16   1 A, 2 B, 4 X, 5 Y, 12 Start          (Android: 3 and 6 are not used)
 *
 * Copyright (c) 2024 Colin Luoma (Dreamwave); report layout changes for the MapleSyrup receiver.
 */

#ifndef DW_HID_REPORT_H
#define DW_HID_REPORT_H

#include <stdint.h>
#include <stddef.h>

#define DW_HID_REPORT_ID   0x01
#define DW_HID_REPORT_LEN  13      /* 0xA1 header + report ID + 11 bytes of data */

/** The controller state to report, as Dreamwave's Maple code reads it (buttons: 1 = pressed). */
typedef struct {
    uint8_t a, b, x, y, start;
    uint8_t up, down, left, right;
    uint8_t joy_x, joy_y;          /* 0-255, 128 centre */
    uint8_t joy_x2, joy_y2;        /* 0-255, 128 centre */
    uint8_t trigger_l, trigger_r;  /* 0-255 */
} dw_pad_t;

/** HID hat value for a D-pad: 0 up, 1 up-right ... 7 up-left, 8 released. Opposite directions cancel. */
uint8_t dw_hid_hat(uint8_t up, uint8_t down, uint8_t left, uint8_t right);

/** Build the interrupt-channel message (0xA1, report ID, data). Returns DW_HID_REPORT_LEN. */
size_t dw_hid_build_report(const dw_pad_t *pad, uint8_t out[DW_HID_REPORT_LEN]);

#endif // DW_HID_REPORT_H
