/**
 * dw_power.h
 *
 * The Pico 2 W's own power readings, for a unit without a fuel gauge (LiPo SHIM or charger board):
 *   VSYS   through the board's 1/3 divider on GPIO29 (ADC3). On the Pico 2 W that pin is shared with the wireless
 *          chip's SPI clock, so it is read with the wireless chip held off (cyw43_thread_enter), as in the SDK's
 *          power_status example.
 *   VBUS   whether USB power is present, read from the wireless chip's WL_GPIO2.
 * On a LiPo SHIM the battery feeds VSYS through its protection switch, so with no USB power VSYS is the battery's
 * voltage (a few mV under it); on the charger-board build it is lower by the Schottky diode's drop, which dw_battery.c adds
 * back (DW_VSYS_DIODE_MV). With USB power VSYS is fed from VBUS instead and says nothing about the battery.
 */

#ifndef DW_POWER_H
#define DW_POWER_H

#include <stdbool.h>
#include <stdint.h>

void dw_power_init(void);

/** VSYS in mV and whether VBUS is present. False if this board can't read them. Takes about 0.3 ms. */
bool dw_power_read(uint16_t *vsys_mv, bool *vbus);

#endif // DW_POWER_H
