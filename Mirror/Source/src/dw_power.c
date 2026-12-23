/**
 * dw_power.c: VSYS and VBUS on the Pico 2 W. See dw_power.h.
 */

#include "dw_power.h"

#include "hardware/adc.h"
#include "pico/cyw43_arch.h"

#define VSYS_SAMPLES 8          /* averaged, to smooth out the converter's noise */

static bool s_ok;               /* this board can read VSYS and VBUS */

void dw_power_init(void)
{
#if defined(PICO_VSYS_PIN) && defined(CYW43_WL_GPIO_VBUS_PIN)
    adc_init();
    s_ok = true;
#endif
}

bool dw_power_read(uint16_t *vsys_mv, bool *vbus)
{
#if defined(PICO_VSYS_PIN) && defined(CYW43_WL_GPIO_VBUS_PIN)
    if (!s_ok)
        return false;
    /* Hold the wireless chip off: its SPI clock is on the same pin as VSYS */
    cyw43_thread_enter();
    *vbus = cyw43_arch_gpio_get(CYW43_WL_GPIO_VBUS_PIN);   /* also makes sure the wireless chip is awake */
    adc_gpio_init(PICO_VSYS_PIN);
    adc_select_input(PICO_VSYS_PIN - ADC_BASE_PIN);
    (void)adc_read();                                      /* the first conversions after switching read low */
    (void)adc_read();
    uint32_t sum = 0;
    for (int i = 0; i < VSYS_SAMPLES; i++)
        sum += adc_read();
    cyw43_thread_exit();                                   /* the driver takes its clock pin back on its next transfer */
    /* 12 bits over 3.3 V, behind a 1/3 divider */
    *vsys_mv = (uint16_t)((sum * 3u * 3300u + (VSYS_SAMPLES * 4096u) / 2) / (VSYS_SAMPLES * 4096u));
    return true;
#else
    (void)vsys_mv; (void)vbus;
    return false;
#endif
}
