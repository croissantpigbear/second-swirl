/**
 * dw_battery.c: the battery, from a MAX17048 fuel gauge or from the Pico's own VSYS. See dw_battery.h.
 *
 * Registers (16-bit, big-endian): VCELL 0x02, SOC 0x04, VERSION 0x08 (0x001x), CRATE 0x16.
 * The gauge works out the charge from the cell voltage alone (its ModelGauge algorithm), so it needs no setup and no
 * sense resistor. Right after the cell is first connected its estimate can be a few percent off; it settles within the
 * first hour of use.
 * Without a gauge: VSYS and VBUS (dw_power.c), the voltage smoothed over about 15 s and turned into a percentage with
 * a LiPo discharge curve.
 */

#include "dw_battery.h"
#include "dw_power.h"

#include <stdio.h>

#include "hardware/i2c.h"
#include "hardware/gpio.h"
#include "pico/time.h"
#include "hardware/timer.h"

#define BAT_I2C          i2c1               /* GP26/GP27 are I2C1's SDA/SCL */
#define BAT_I2C_HZ       100000
#define BAT_TIMEOUT_US   3000
#define BAT_READ_MS      2000
#define BAT_RETRY_MS     5000               /* no gauge: look again this often (it may be plugged in later) */

#define REG_VCELL        0x02
#define REG_SOC          0x04
#define REG_VERSION      0x08
#define REG_CRATE        0x16

/* Charging when the charge rises faster than this, and no longer once it rises slower than CHG_OFF: hysteresis, so
 * the flag doesn't flicker at the end of a charge. In CRATE bits (0.208 %/h each). */
#define CHG_ON           10                 /* about +2 %/h */
#define CHG_OFF          2                  /* about +0.4 %/h */

static dw_battery_t s_bat;                  /* the latest reading: dw_battery_get() */
static uint32_t s_next_ms;                  /* when to read again */
static bool s_inited;
static bool s_gauge_seen;                   /* a gauge answered at some point: keep looking for it if it goes away */
static uint32_t s_vsys_ema;                 /* smoothed VSYS voltage, mV x 16 (keeps small steps); 0 = start again */

/* Charger-board build: the battery reaches VSYS through a Schottky diode, which drops about 0.3 V at the mirror's
 * current. Added back before the voltage is turned into a percentage. 0 for the LiPo SHIM. */
#ifndef DW_VSYS_DIODE_MV
#define DW_VSYS_DIODE_MV 0
#endif

/* VBUS present = "charging" (the bolt). LiPo SHIM: it charges from VBUS. Charger-board build: VBUS is the optional
 * wire from the charger's IN+ (a cable in the charger's USB-C), or the Pico's own micro-USB. The battery must never be
 * wired to VBUS: it goes to VSYS through the diode, or the Pico sees "USB" all the time (bolt and dashes). */

/* Voltage under load -> charge, for a LiPo/Li-ion cell (4.2 V full). Not a straight line:
 * from 80 % down to 20 % the voltage falls only 0.3 V, so a small error in the voltage is a large one in the percentage. */
static const struct { uint16_t mv; uint8_t pct; } CURVE[] = {
    { 3300, 0 }, { 3500, 3 }, { 3620, 10 }, { 3670, 20 }, { 3710, 30 }, { 3750, 40 }, { 3790, 50 },
    { 3840, 60 }, { 3900, 70 }, { 3970, 80 }, { 4050, 90 }, { 4150, 100 },
};

/* Find the two points of the curve around `mv` and go in a straight line between them */
uint8_t dw_battery_pct_from_mv(uint16_t mv)
{
    const unsigned n = sizeof(CURVE) / sizeof(CURVE[0]);
    if (mv <= CURVE[0].mv) return 0;
    if (mv >= CURVE[n - 1].mv) return 100;
    unsigned i = 1;
    while (mv > CURVE[i].mv) i++;
    unsigned d = CURVE[i].mv - CURVE[i - 1].mv, k = mv - CURVE[i - 1].mv;
    return (uint8_t)(CURVE[i - 1].pct + ((CURVE[i].pct - CURVE[i - 1].pct) * k + d / 2) / d);
}

dw_battery_t dw_battery_decode(uint16_t vcell, uint16_t soc, int16_t crate, bool was_charging)
{
    dw_battery_t b = { 0 };
    b.present = true;
    b.pct_known = true;
    b.source = DW_BAT_SRC_GAUGE;
    b.mv = (uint16_t)(((uint32_t)vcell * 78125u + 500000u) / 1000000u);    /* 78.125 uV per bit */
    unsigned pct = (soc + 128u) >> 8;                                       /* 1/256 % per bit, rounded */
    b.pct = (uint8_t)(pct > 100 ? 100 : pct);                               /* it reads up to ~102 % when full */
    b.rate_tenths = (int16_t)(((int32_t)crate * 208 + (crate >= 0 ? 50 : -50)) / 100);   /* 0.208 %/h per bit */
    b.charging = was_charging ? crate > CHG_OFF : crate >= CHG_ON;
    return b;
}

/* One 16-bit register from the gauge. The timeout keeps a dead or half-wired bus from hanging the unit. */
static bool read_reg(uint8_t reg, uint16_t *out)
{
    uint8_t v[2];
    if (i2c_write_timeout_us(BAT_I2C, DW_BATTERY_I2C_ADDR, &reg, 1, true, BAT_TIMEOUT_US) != 1)
        return false;
    if (i2c_read_timeout_us(BAT_I2C, DW_BATTERY_I2C_ADDR, v, 2, false, BAT_TIMEOUT_US) != 2)
        return false;
    *out = (uint16_t)(v[0] << 8 | v[1]);
    return true;
}

/* GP26/GP27 as the I2C bus (again, after line_level() has used them as plain pins) */
static void pins_i2c(void)
{
    gpio_set_function(DW_BATTERY_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(DW_BATTERY_SCL_PIN, GPIO_FUNC_I2C);
    gpio_pull_up(DW_BATTERY_SDA_PIN);           /* the breakout has its own pull-ups; these only keep a bare bus idle */
    gpio_pull_up(DW_BATTERY_SCL_PIN);
}

/* Read a bus line as a plain input with the Pico's pull-up or pull-down on */
static bool line_level(unsigned pin, bool pull_up)
{
    gpio_init(pin);                             /* SIO input */
    gpio_set_dir(pin, false);
    if (pull_up) gpio_pull_up(pin); else gpio_pull_down(pin);
    busy_wait_us(100);
    return gpio_get(pin);
}

/* No MAX17048: work out why, for the screen */
static void diagnose(dw_battery_t *b)
{
    b->diag_value = 0;
    /* With the Pico's weak pull-up a line should read high. Low: something pulls it down hard, usually the board's own
     * pull-up resistors going to an unpowered VIN. */
    bool sda_up = line_level(DW_BATTERY_SDA_PIN, true), scl_up = line_level(DW_BATTERY_SCL_PIN, true);
    /* With the Pico's weak pull-down a line should still read high: the board's 10k pull-ups win. Low: no pull-ups. */
    bool sda_dn = line_level(DW_BATTERY_SDA_PIN, false), scl_dn = line_level(DW_BATTERY_SCL_PIN, false);
    pins_i2c();
    if (!sda_up)             { b->diag = DW_BAT_DIAG_SDA_LOW;   return; }
    if (!scl_up)             { b->diag = DW_BAT_DIAG_SCL_LOW;   return; }
    if (!sda_dn || !scl_dn)  { b->diag = DW_BAT_DIAG_NO_PULLUP; return; }

    /* The bus looks right: does anything answer? */
    for (uint8_t a = 0x08; a < 0x78; a++)
    {
        uint8_t d;
        if (i2c_read_timeout_us(BAT_I2C, a, &d, 1, false, BAT_TIMEOUT_US) == 1)
        {
            b->diag = DW_BAT_DIAG_OTHER_ADDR;
            b->diag_value = a;
            return;
        }
    }
    b->diag = DW_BAT_DIAG_NO_REPLY;
}

const char *dw_battery_diag_text(const dw_battery_t *b, char *buf, unsigned n)
{
    switch (b->present ? DW_BAT_DIAG_NONE : b->diag)
    {
        case DW_BAT_DIAG_SDA_LOW:    snprintf(buf, n, "SDA low");             break;
        case DW_BAT_DIAG_SCL_LOW:    snprintf(buf, n, "SCL low");             break;
        case DW_BAT_DIAG_NO_PULLUP:  snprintf(buf, n, "no pull-ups");         break;
        case DW_BAT_DIAG_NO_REPLY:   snprintf(buf, n, "no reply");                   break;
        case DW_BAT_DIAG_OTHER_ADDR: snprintf(buf, n, "found 0x%02X", b->diag_value); break;
        case DW_BAT_DIAG_BAD_ID:     snprintf(buf, n, "id %04X", b->diag_value);     break;
        default:                     if (n) buf[0] = '\0';                          break;
    }
    return buf;
}

void dw_battery_init(void)
{
    i2c_init(BAT_I2C, BAT_I2C_HZ);
    pins_i2c();
    dw_power_init();
    s_bat = (dw_battery_t){ 0 };
    s_gauge_seen = false;
    s_vsys_ema = 0;
    s_next_ms = 0;
    s_inited = true;
    dw_battery_task();                          /* a first reading straight away, so the screen starts with it */
}

/* No gauge: VSYS and VBUS. Keeps the gauge's diagnosis (diag) for the screen if VSYS can't be read either. */
static bool read_vsys(dw_battery_t *b)
{
    uint16_t mv; bool vbus;
    if (!dw_power_read(&mv, &vbus))
        return false;
    mv = (uint16_t)(mv + DW_VSYS_DIODE_MV);
    bool had = b->present && b->source == DW_BAT_SRC_VSYS;
    b->present = true;
    b->source = DW_BAT_SRC_VSYS;
    b->charging = vbus;
    b->rate_tenths = 0;
    if (vbus)
    {
        /* USB power feeds VSYS: the battery can't be seen. Start the average again once it is unplugged. */
        b->pct_known = false;
        s_vsys_ema = 0;
        b->mv = mv;
    }
    else
    {
        s_vsys_ema = s_vsys_ema ? s_vsys_ema - (s_vsys_ema >> 3) + mv * 2u : mv * 16u;   /* 1/8 per 2 s */
        b->mv = (uint16_t)((s_vsys_ema + 8) / 16);
        b->pct = dw_battery_pct_from_mv(b->mv);
        b->pct_known = true;
    }
    if (!had)
        printf("[battery] no fuel gauge: reading VSYS (%u mV)%s\r\n", mv, vbus ? ", on USB power" : "");
    return true;
}

/* Runs on every pass of the main loop, but only does something every 2 s: try the gauge (for the first 3 minutes, or always
 * once one has been seen), otherwise read VSYS. */
void dw_battery_task(void)
{
    if (!s_inited)
        return;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    if ((int32_t)(now - s_next_ms) < 0)
        return;

    /* the gauge, while it may still turn up */
    bool look = s_gauge_seen || now < DW_BATTERY_DIAG_SHOW_MS;
    uint16_t ver = 0, vcell, soc, crate;
    bool was_gauge = s_bat.present && s_bat.source == DW_BAT_SRC_GAUGE;
    bool id_ok = look && read_reg(REG_VERSION, &ver) && (ver & 0xFFF0u) == 0x0010u;
    bool answered = id_ok || ver != 0;      /* something replied, even if it isn't a MAX17048 */
    if (id_ok && read_reg(REG_VCELL, &vcell) && read_reg(REG_SOC, &soc) && read_reg(REG_CRATE, &crate))
    {
        s_bat = dw_battery_decode(vcell, soc, (int16_t)crate, was_gauge && s_bat.charging);
        if (!was_gauge)
            printf("[battery] MAX17048 found: %u%%, %u mV\r\n", s_bat.pct, s_bat.mv);
        s_gauge_seen = true;
        s_vsys_ema = 0;
        s_next_ms = now + BAT_READ_MS;
        return;
    }
    if (was_gauge)
        printf("[battery] fuel gauge stopped answering\r\n");
    if (look)
    {
        if (answered && !id_ok)
        {
            s_bat.diag = DW_BAT_DIAG_BAD_ID;
            s_bat.diag_value = ver;
        }
        else
            diagnose(&s_bat);
    }
    if (was_gauge)
        s_bat.present = false;
    if (!read_vsys(&s_bat))
    {
        s_bat.present = false;
        s_bat.pct_known = false;
        s_bat.charging = false;
        s_bat.source = DW_BAT_SRC_NONE;
        if (look)
            printf("[battery] no MAX17048: %s\r\n", dw_battery_diag_text(&s_bat, (char[24]){0}, 24));
    }
    s_next_ms = now + (s_bat.present ? BAT_READ_MS : BAT_RETRY_MS);
}

dw_battery_t dw_battery_get(void)
{
    return s_bat;
}
