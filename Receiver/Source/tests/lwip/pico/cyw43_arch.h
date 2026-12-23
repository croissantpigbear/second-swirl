#pragma once
#define CYW43_AUTH_OPEN 0
#define CYW43_WL_GPIO_LED_PIN 0
int cyw43_arch_init(void);
void cyw43_arch_enable_ap_mode(const char *ssid, const char *pw, unsigned auth);
void cyw43_arch_poll(void);
void cyw43_arch_lwip_begin(void);
void cyw43_arch_lwip_end(void);
void cyw43_arch_gpio_put(unsigned p, int v);
