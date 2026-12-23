/**
 * dw_hid_descriptors.h
 *
 * HID descriptors: the bytes that tell the other side what a gamepad report contains and in which order. The mirror uses
 * the "gamepad" one. "basic" is Dreamwave's original (DW_HID_LAYOUT_BASIC builds); "xbox" is not used.
 *
 * Copyright (c) 2024 Colin Luoma
 */

#ifndef DREAMWAVE_DW_HID_DESCRIPTORS_H
#define DREAMWAVE_DW_HID_DESCRIPTORS_H

#define DW_HID_DESCRIPTOR_BASIC_SIZE 46
#define DW_HID_DESCRIPTOR_XBOX_SIZE  334
#define DW_HID_DESCRIPTOR_GAMEPAD_SIZE 81

extern const uint8_t dw_hid_descriptor_basic[DW_HID_DESCRIPTOR_BASIC_SIZE];
extern const uint8_t dw_hid_descriptor_xbox[DW_HID_DESCRIPTOR_XBOX_SIZE];
extern const uint8_t dw_hid_descriptor_gamepad[DW_HID_DESCRIPTOR_GAMEPAD_SIZE];

#endif //DREAMWAVE_DW_HID_DESCRIPTORS_H
