/* Stand-in for BTstack's btstack.h: just what src/link/rx_link.c uses. Implemented by fake_btstack.c.
 * Test event packets use this layout: [0] event type, [1] status, [2..3] local cid (little-endian). */
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef uint8_t bd_addr_t[6];
typedef void (*btstack_packet_handler_t)(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size);

#define HCI_EVENT_PACKET            0x04
#define L2CAP_DATA_PACKET           0x06
#define ERROR_CODE_SUCCESS          0x00
#define L2CAP_EVENT_CHANNEL_OPENED  0x70
#define L2CAP_EVENT_CHANNEL_CLOSED  0x71
#define L2CAP_EVENT_CAN_SEND_NOW    0x78

static inline uint8_t  hci_event_packet_get_type(const uint8_t *p)                    { return p[0]; }
static inline uint8_t  l2cap_event_channel_opened_get_status(const uint8_t *p)        { return p[1]; }
static inline uint16_t l2cap_event_channel_opened_get_local_cid(const uint8_t *p)     { return (uint16_t)(p[2] | p[3] << 8); }
static inline uint16_t l2cap_event_channel_closed_get_local_cid(const uint8_t *p)     { return (uint16_t)(p[2] | p[3] << 8); }
static inline uint16_t l2cap_event_can_send_now_get_local_cid(const uint8_t *p)       { return (uint16_t)(p[2] | p[3] << 8); }

uint8_t l2cap_create_channel(btstack_packet_handler_t handler, bd_addr_t address, uint16_t psm, uint16_t mtu, uint16_t *out_cid);
uint8_t l2cap_request_can_send_now_event(uint16_t local_cid);
uint8_t l2cap_send(uint16_t local_cid, const uint8_t *data, uint16_t len);
