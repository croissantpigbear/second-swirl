/* fake_btstack.c: a recording stand-in for the BTstack L2CAP calls rx_link.c makes (see sdk/btstack.h). */
#include "fake_btstack.h"
#include <string.h>

fake_bt_t fake_bt;

void fake_bt_reset(void) { memset(&fake_bt, 0, sizeof(fake_bt)); fake_bt.next_cid = 0x40; }

uint8_t l2cap_create_channel(btstack_packet_handler_t handler, bd_addr_t address, uint16_t psm, uint16_t mtu, uint16_t *out_cid)
{
    fake_bt.creates++;
    fake_bt.handler = handler;
    memcpy(fake_bt.addr, address, 6);
    fake_bt.psm = psm;
    fake_bt.mtu = mtu;
    *out_cid = fake_bt.next_cid;
    return fake_bt.create_result;
}

uint8_t l2cap_request_can_send_now_event(uint16_t local_cid)
{
    fake_bt.can_send_requests++;
    fake_bt.can_send_cid = local_cid;
    fake_bt.can_send_waiting = 1;
    return 0;
}

uint8_t l2cap_send(uint16_t local_cid, const uint8_t *data, uint16_t len)
{
    if (fake_bt.n_sent < FAKE_BT_MAX_SENT && len <= FAKE_BT_MAX_LEN)
    {
        memcpy(fake_bt.sent[fake_bt.n_sent], data, len);
        fake_bt.sent_len[fake_bt.n_sent] = len;
        fake_bt.sent_cid[fake_bt.n_sent] = local_cid;
        fake_bt.n_sent++;
    }
    return 0;
}

static void event(uint8_t type, uint8_t status, uint16_t cid)
{
    uint8_t p[4] = { type, status, (uint8_t)cid, (uint8_t)(cid >> 8) };
    fake_bt.handler(HCI_EVENT_PACKET, 0, p, sizeof(p));
}
void fake_bt_open(uint8_t status)   { event(L2CAP_EVENT_CHANNEL_OPENED, status, fake_bt.next_cid); }
void fake_bt_close(void)            { event(L2CAP_EVENT_CHANNEL_CLOSED, 0, fake_bt.next_cid); }

int fake_bt_pump(void)
{
    int n = 0;
    while (fake_bt.can_send_waiting && n < 100)
    {
        fake_bt.can_send_waiting = 0;
        event(L2CAP_EVENT_CAN_SEND_NOW, 0, fake_bt.can_send_cid);
        n++;
    }
    return n;
}

void fake_bt_data(const uint8_t *data, uint16_t len)
{
    uint8_t buf[FAKE_BT_MAX_LEN];
    memcpy(buf, data, len);
    fake_bt.handler(L2CAP_DATA_PACKET, fake_bt.next_cid, buf, len);
}
