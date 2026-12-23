/* The receiver's saved address: written to flash only when it is a different one (dw_bt_tlv.c) */
#include <stdio.h>
#include <string.h>
#include "bluetooth.h"
#include "btstack_tlv.h"
#include "dw_bt_tlv.h"

static uint8_t flash[6]; static int have, writes, fails, checks, broken;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static int get(void *c, uint32_t t, uint8_t *b, uint32_t n) { (void)c; (void)t; if (!have) return 0; memcpy(b, flash, n); return 6; }
static int put(void *c, uint32_t t, const uint8_t *d, uint32_t n)
{ (void)c; (void)t; if (broken) return 1; writes++; have = 1; memcpy(flash, d, n); return 0; }
static const btstack_tlv_t impl = { get, put, NULL };
void btstack_tlv_get_instance(const btstack_tlv_t **i, void **c) { static int ctx; *i = &impl; *c = &ctx; }

int main(void)
{
    uint8_t a[6] = { 1, 2, 3, 4, 5, 6 }, b[6] = { 1, 2, 3, 4, 5, 7 }, r[6];
    dw_bt_tlv_init();
    CHECK(dw_bt_tlv_get_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, r) == 0);
    broken = 1; CHECK(dw_bt_tlv_set_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, a) != 0); broken = 0;
    for (int i = 0; i < 5; i++) CHECK(dw_bt_tlv_set_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, a) == 0);
    CHECK(writes == 1);
    CHECK(dw_bt_tlv_set_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, b) == 0 && writes == 2);
    CHECK(dw_bt_tlv_get_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, r) == 6 && memcmp(r, b, 6) == 0);
    printf("test_tlv: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
