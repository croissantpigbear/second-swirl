/* Host stand-in for Bluepad32's controller/uni_gamepad.h: the fields and constants hid_map.c uses, with Bluepad32's values. */
#ifndef HOST_UNI_GAMEPAD_H
#define HOST_UNI_GAMEPAD_H
#include <stdint.h>
enum { DPAD_UP = 1 << 0, DPAD_DOWN = 1 << 1, DPAD_RIGHT = 1 << 2, DPAD_LEFT = 1 << 3 };
enum { BUTTON_A = 1 << 0, BUTTON_B = 1 << 1, BUTTON_X = 1 << 2, BUTTON_Y = 1 << 3,
       BUTTON_SHOULDER_L = 1 << 4, BUTTON_SHOULDER_R = 1 << 5, BUTTON_TRIGGER_L = 1 << 6, BUTTON_TRIGGER_R = 1 << 7 };
enum { MISC_BUTTON_SYSTEM = 1 << 0, MISC_BUTTON_SELECT = 1 << 1, MISC_BUTTON_START = 1 << 2 };
typedef struct {
    uint8_t  dpad;
    int32_t  axis_x, axis_y, axis_rx, axis_ry;
    int32_t  brake, throttle;
    uint16_t buttons;
    uint8_t  misc_buttons;
} uni_gamepad_t;
#endif
