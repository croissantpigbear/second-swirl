#pragma once
#include "btstack.h"

#define FAKE_BT_MAX_SENT 64
#define FAKE_BT_MAX_LEN  256

typedef struct {
    btstack_packet_handler_t handler;
    uint8_t  addr[6];
    uint16_t psm, mtu, next_cid;
    uint8_t  create_result;
    int      creates, can_send_requests, can_send_waiting;
    uint16_t can_send_cid;
    int      n_sent;
    uint8_t  sent[FAKE_BT_MAX_SENT][FAKE_BT_MAX_LEN];
    uint16_t sent_len[FAKE_BT_MAX_SENT], sent_cid[FAKE_BT_MAX_SENT];
} fake_bt_t;

extern fake_bt_t fake_bt;
void fake_bt_reset(void);
void fake_bt_open(uint8_t status);
void fake_bt_close(void);
int  fake_bt_pump(void);                       /* deliver CAN_SEND_NOW until nothing is waiting; returns how many */
void fake_bt_data(const uint8_t *data, uint16_t len);
