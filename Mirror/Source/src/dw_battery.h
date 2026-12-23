/**
 * dw_battery.h
 *
 * The mirror's battery, from one of two sources:
 *   1. a MAX17048 fuel gauge (Adafruit's breakout or similar) on its own I2C bus, if one answers:
 *      GP26 (pin 31) SDA, GP27 (pin 32) SCL, I2C1, address 0x36. The gauge is powered by the cell itself.
 *   2. otherwise the Pico's own VSYS and VBUS (dw_power.h): the percentage estimated from the battery's voltage, and
 *      "charging" whenever USB power is present. Made for the Pimoroni LiPo SHIM, which charges from VBUS; it also
 *      gives a rough percentage on the charger-board build (VSYS is the battery there too), where VBUS is the optional
 *      wire from the charger's IN+, so the bolt shows while a cable is in the charger.
 *      While USB power is present VSYS is fed from it, so the percentage is unknown (dashes and the charging bolt).
 * The gauge is looked for during the first 3 minutes only; a unit without one stops looking after that.
 * Runs on core 0, from the main loop: a read every 2 s takes about 1 ms.
 */

#ifndef DW_BATTERY_H
#define DW_BATTERY_H

#include <stdbool.h>
#include <stdint.h>

#define DW_BATTERY_SDA_PIN   26
#define DW_BATTERY_SCL_PIN   27
#define DW_BATTERY_I2C_ADDR  0x36
#define DW_BATTERY_LOW_PCT   20             /* below this the OLED warns (the colour screen too: dw_ui.c) */
#define DW_BATTERY_DIAG_SHOW_MS  180000u    /* the screen explains a missing gauge for this long after power-on */

/* Why no gauge was found (worked out on each failed attempt), shown on the screen to help with the wiring */
typedef enum {
    DW_BAT_DIAG_NONE = 0,       /* found, or not looked yet */
    DW_BAT_DIAG_SDA_LOW,        /* SDA reads low even with the Pico's pull-up: unpowered board (VIN?) or a short */
    DW_BAT_DIAG_SCL_LOW,
    DW_BAT_DIAG_NO_PULLUP,      /* the lines float: the board's pull-ups are not there (VIN or GND not connected?) */
    DW_BAT_DIAG_NO_REPLY,       /* the bus is fine but nothing answers: the gauge has no power from the battery,
                                   or SDA and SCL are swapped */
    DW_BAT_DIAG_OTHER_ADDR,     /* something else answers (value = its address) */
    DW_BAT_DIAG_BAD_ID,         /* 0x36 answers, but not as a MAX17048 (value = its VERSION register) */
} dw_battery_diag_t;

typedef enum { DW_BAT_SRC_NONE = 0, DW_BAT_SRC_GAUGE, DW_BAT_SRC_VSYS } dw_battery_source_t;

typedef struct {
    bool     present;       /* there is a reading (from the gauge, or from VSYS/VBUS) */
    bool     pct_known;     /* pct means something (not while USB power hides the battery from VSYS) */
    dw_battery_source_t source;
    uint8_t  pct;           /* state of charge, 0..100 */
    uint16_t mv;            /* cell voltage */
    bool     charging;      /* gauge: the charge is going up; VSYS: USB power is present */
    int16_t  rate_tenths;   /* %/hour x 10, + charging, - discharging */
    dw_battery_diag_t diag; /* when not present: why */
    uint16_t diag_value;
} dw_battery_t;

void dw_battery_init(void);
void dw_battery_task(void);
dw_battery_t dw_battery_get(void);

/** A few words on why no gauge was found ("no reply", "SDA low"...), or "" when there is nothing to say. */
const char *dw_battery_diag_text(const dw_battery_t *b, char *buf, unsigned n);

/**
 * Pure: the MAX17048's raw VCELL (78.125 uV per bit), SOC (1/256 % per bit) and CRATE (0.208 %/h per bit, signed)
 * into a dw_battery_t. `was_charging` gives the charging flag its hysteresis.
 */
dw_battery_t dw_battery_decode(uint16_t vcell, uint16_t soc, int16_t crate, bool was_charging);

/** Pure: a LiPo cell's charge (0..100) from its voltage under the mirror's light load (about 100 mA). */
uint8_t dw_battery_pct_from_mv(uint16_t mv);

#endif // DW_BATTERY_H
