/* The charger-board build (DW_VSYS_DIODE_MV=300): the diode added back; VBUS (the charger's IN+ wire) = the bolt. */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include "dw_battery.h"
#include "dw_power.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static uint64_t now_us;
absolute_time_t get_absolute_time(void) { return now_us; }
static void wait_ms(unsigned ms) { now_us += (uint64_t)ms * 1000; }
void busy_wait_us(uint64_t us) { (void)us; }
void gpio_set_function(unsigned p, int f) { (void)p; (void)f; }
void gpio_pull_up(unsigned p) { (void)p; }
void gpio_pull_down(unsigned p) { (void)p; }
void gpio_init(unsigned p) { (void)p; }
void gpio_set_dir(unsigned p, bool o) { (void)p; (void)o; }
bool gpio_get(unsigned p) { (void)p; return true; }
i2c_inst_t *i2c1 = (i2c_inst_t *)2;
unsigned i2c_init(i2c_inst_t *i, unsigned hz) { (void)i; return hz; }
int i2c_write_timeout_us(i2c_inst_t *i, uint8_t a, const uint8_t *s, size_t n, bool ns, unsigned t)
{ (void)i; (void)a; (void)s; (void)n; (void)ns; (void)t; return -2; }                  /* no fuel gauge */
int i2c_read_timeout_us(i2c_inst_t *i, uint8_t a, uint8_t *d, size_t n, bool ns, unsigned t)
{ (void)i; (void)a; (void)d; (void)n; (void)ns; (void)t; return -2; }
static bool fake_vbus; static uint16_t fake_vsys;
void dw_power_init(void) {}
bool dw_power_read(uint16_t *mv, bool *vbus) { *mv = fake_vsys; *vbus = fake_vbus; return true; }
int main(void)
{
    fake_vbus = false; fake_vsys = 3700; dw_battery_init();
    dw_battery_t b = dw_battery_get();
    CHECK(b.present && b.pct_known && b.mv == 4000 && !b.charging);       /* the diode's 0.3 V added back */
    fake_vbus = true; fake_vsys = 4750;
    wait_ms(3000); dw_battery_task(); b = dw_battery_get();
    CHECK(b.present && !b.pct_known && b.charging);                       /* a cable in: the bolt, and dashes */
    printf("test_charger: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
