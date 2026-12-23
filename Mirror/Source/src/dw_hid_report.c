/**
 * dw_hid_report.c: see dw_hid_report.h. Must match dw_hid_descriptor_gamepad in dw_hid_descriptors.c.
 */

#include "dw_hid_report.h"

/* A D-pad as one of eight directions, looked up from up/down and left/right */
uint8_t dw_hid_hat(uint8_t up, uint8_t down, uint8_t left, uint8_t right)
{
    int v = (up ? 1 : 0) - (down ? 1 : 0);      /* +1 up, -1 down */
    int h = (right ? 1 : 0) - (left ? 1 : 0);   /* +1 right, -1 left */
    static const uint8_t hat[3][3] = {
        /* h = -1  0  +1 */
        {  5,  4,  3 },     /* v = -1 (down) */
        {  6,  8,  2 },     /* v =  0        */
        {  7,  0,  1 },     /* v = +1 (up)   */
    };
    return hat[v + 1][h + 1];
}

/* 0..255 -> 0..1023, rounded */
static uint16_t trigger_10bit(uint8_t v) { return (uint16_t)(((uint32_t)v * 1023u + 127u) / 255u); }

size_t dw_hid_build_report(const dw_pad_t *p, uint8_t out[DW_HID_REPORT_LEN])
{
    uint16_t tl = trigger_10bit(p->trigger_l);
    uint16_t tr = trigger_10bit(p->trigger_r);
    uint16_t buttons = (uint16_t)((p->a     ? 1u << 0  : 0) |     /* button 1  */
                                  (p->b     ? 1u << 1  : 0) |     /* button 2  */
                                  (p->x     ? 1u << 3  : 0) |     /* button 4  */
                                  (p->y     ? 1u << 4  : 0) |     /* button 5  */
                                  (p->start ? 1u << 11 : 0));     /* button 12 */
    out[0]  = 0xA1;                         /* DATA | INPUT */
    out[1]  = DW_HID_REPORT_ID;
    out[2]  = p->joy_x;                     /* X  */
    out[3]  = p->joy_y;                     /* Y  */
    out[4]  = p->joy_x2;                    /* Z  */
    out[5]  = p->joy_y2;                    /* Rz */
    out[6]  = (uint8_t)tl;                  /* Brake, 16 bits little-endian */
    out[7]  = (uint8_t)(tl >> 8);
    out[8]  = (uint8_t)tr;                  /* Accelerator */
    out[9]  = (uint8_t)(tr >> 8);
    out[10] = dw_hid_hat(p->up, p->down, p->left, p->right) & 0x0F;   /* hat in the low nibble, 4 bits padding */
    out[11] = (uint8_t)buttons;
    out[12] = (uint8_t)(buttons >> 8);
    return DW_HID_REPORT_LEN;
}
