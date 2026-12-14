#pragma once

#include <stdint.h>
#include "controller.h"
#include <controller/uni_gamepad.h>

// Map a Bluepad32 normalised gamepad struct to a Dreamcast controller state.
// Called from bt.c's on_controller_data callback.
//
// gp    : Bluepad32 gamepad data (axes –512..+511, triggers 0..1023, buttons bitmask)
// state : output — updated with the mapped Dreamcast controller state
void hid_map_gamepad(const uni_gamepad_t *gp, dc_controller_state_t *state);

// Stick dead zone. Each stick gets a round (radial) dead zone: the stick's distance from centre is measured, so a
// slightly worn stick resting off-centre in any direction reads as centred, and diagonals are not squared off.
// The inner size used is the larger of the web config's "deadzone_inner" and the floor for the pad in use, which bt.c
// sets before each report from the pad's type (hid_map_deadzone_for_type()).
#define HID_DZ_FLOOR_DEFAULT    15      // % : most pads (potentiometer sticks rest a few % off centre and drift with wear)
#define HID_DZ_FLOOR_XBOX       22      // % : Xbox pads, near Microsoft's own recommendation (about 24 %)
void    hid_map_set_deadzone_floor(uint8_t pct);
uint8_t hid_map_deadzone_for_type(int controller_type);   // Bluepad32 CONTROLLER_TYPE_*

// Pure: one stick (axes -512..511) to Dreamcast values (0..255, 128 = centre). Exposed for tests.
void hid_map_stick(int32_t x, int32_t y, uint8_t inner_pct, uint8_t outer_pct, uint8_t *out_x, uint8_t *out_y);
