/**
 * dw_bt_hid.c
 *
 * The mirror's Bluetooth: a gamepad to the outside, with the receiver's private channel beside it (see dw_bt_hid.h).
 *
 * How a connection goes:
 *   1. power-on. A receiver is remembered (dw_bt_tlv.c): call it. None: be discoverable until one connects (pairing).
 *   2. the HID (gamepad) connection opens. The receiver's address is saved for next time.
 *   3. the receiver opens the private L2CAP channel. Its messages go to dw_link.c, the VMU picture also to the screen.
 *   4. connection lost: three quick tries to reconnect, then one every few seconds for as long as it takes.
 *
 * BTstack works with events: it calls the two "packet handlers" below when something happens, and to send anything we first
 * ask for a "can send now" event and send when that arrives. All of it runs on core 0, from the main loop.
 *
 * Modified from https://github.com/bluekitchen/btstack/blob/master/example/hid_keyboard_demo.c
 * Copyright (C) 2014 BlueKitchen GmbH
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

#include "btstack.h"
#include "dw_bt_hid.h"
#include "dw_screen.h"
#include "dw_link.h"
#include "maple.h"
#include "dw_config.h"
#include "dw_bt_tlv.h"
#include "dw_hid_descriptors.h"
#include "dw_hid_report.h"
#include "utils.h"

#define HID_NO_BOOT_MODE false
#define HID_YES_BOOT_MODE true

// variables from maple
extern mp_dreamcast_t * mpb;
extern controller_condition_t cond;

static const char hid_device_name[] = DW_CONTROLLER_NAME;
/* Our place in BTstack's list of event listeners */
static btstack_packet_callback_registration_t hci_event_callback_registration;

static bd_addr_t host_addr;                 // last connected-to BT host
static bool found_last_host_addr = false;   // do we have a previous BT host address? Either in TLV or from
                                            // a new connection
// The service records other devices read to learn what this is: the HID descriptor, and the vendor and product IDs
static uint8_t hid_service_buffer[720];
static uint8_t device_id_sdp_service_buffer[100];

// HID connection ID, 0 = not connected
static uint16_t hid_cid;

// Connection states
static dw_bt_connection_state_t state = DW_BT_STATE_IDLE;
static uint8_t reconnect_attempts = 0;      // quick tries made since the connection was lost
static btstack_timer_source_t reconnect_timer;


// Which HID layout to send. The Android gamepad layout (default) is what Bluepad32 / MapleSyrup receivers understand.
// Build with -DDW_HID_LAYOUT_BASIC for the original raw layout used with Pico2Maple.
#ifdef DW_HID_LAYOUT_BASIC
#define DW_HID_DESCRIPTOR       dw_hid_descriptor_basic
#define DW_HID_DESCRIPTOR_SIZE  DW_HID_DESCRIPTOR_BASIC_SIZE
#else
#define DW_HID_DESCRIPTOR       dw_hid_descriptor_gamepad
#define DW_HID_DESCRIPTOR_SIZE  DW_HID_DESCRIPTOR_GAMEPAD_SIZE
#endif

/**
 * Send HID controller report, populated with data from the latest Maple Controller Condition
 */
static void send_report_from(const controller_condition_t *c);

void send_controller_report()
{
    send_report_from(&cond);
}

/* ---- screen-only mode ----
 * With no Dreamcast controller plugged in, Dreamwave stays connected (for the receiver's screen link and the button) but
 * sends no gamepad reports, so it cannot fight a PS5 or other pad that is connected to the receiver. It sends one
 * "nothing pressed" report when the controller goes away, then checks again every DW_IDLE_POLL_MS. */
#define DW_IDLE_POLL_MS 100
static btstack_timer_source_t idle_timer;
static bool pad_was_present = false;    // a report from a real controller has been sent since it was last released


/* A Dreamcast controller is wired to this unit and answering (never, on a normal mirror) */
static bool pad_present(void)
{
    return mpb && mpb->state == MP_DREAMCAST_STATE_RUNNING;
}

/* Idle time over: ask to send again, which brings us back to on_can_send_now() */
static void idle_timer_handler(btstack_timer_source_t *ts)
{
    (void)ts;
    if (hid_cid)
        hid_device_request_can_send_now_event(hid_cid);
}

/* The radio is free for a HID report. With a controller: send its state and ask again straight away, so reports go out as
 * fast as the radio takes them. Without: stay silent and look again after DW_IDLE_POLL_MS. */
static void on_can_send_now(void)
{
    if (pad_present())
    {
        send_controller_report();
        pad_was_present = true;
        hid_device_request_can_send_now_event(hid_cid);
        return;
    }
    if (pad_was_present)
    {
        static const controller_condition_t neutral = DEFAULT_CONTROLLER_CONDITION;
        send_report_from(&neutral);         // release anything that was held when it was unplugged
        pad_was_present = false;
    }
    btstack_run_loop_remove_timer(&idle_timer);
    btstack_run_loop_set_timer(&idle_timer, DW_IDLE_POLL_MS);
    btstack_run_loop_set_timer_handler(&idle_timer, &idle_timer_handler);
    btstack_run_loop_add_timer(&idle_timer);
}

/* Pack a controller state into the chosen HID layout and send it */
static void send_report_from(const controller_condition_t *c)
{
#ifdef DW_HID_LAYOUT_BASIC
    uint8_t report[] = {
        (uint8_t)0xA1,  // 0xA1 Input Report
        (uint8_t)0x01,  // 0x01 Report ID
        (uint8_t)c->joy_x,
        (uint8_t)c->joy_y,
        (uint8_t)c->trigger_right,
        (uint8_t)c->trigger_left,
        (uint8_t) (c->a | (c->b << 1) | (c->x << 2) | (c->y << 3) | (c->d_up << 4) | (c->d_down << 5) | (c->d_left << 6) | (c->d_right << 7)),
        (uint8_t) c->start
    };
    hid_device_send_interrupt_message(hid_cid, &report[0], sizeof(report));
#else
    dw_pad_t pad = {
        .a = c->a, .b = c->b, .x = c->x, .y = c->y, .start = c->start,
        .up = c->d_up, .down = c->d_down, .left = c->d_left, .right = c->d_right,
        .joy_x = c->joy_x, .joy_y = c->joy_y,
        .joy_x2 = 128, .joy_y2 = 128,           // a standard pad has one stick; Dreamwave does not read a second one
        .trigger_l = c->trigger_left, .trigger_r = c->trigger_right,
    };
    uint8_t report[DW_HID_REPORT_LEN];
    size_t len = dw_hid_build_report(&pad, report);
    hid_device_send_interrupt_message(hid_cid, report, (uint16_t)len);
#endif
}


/* Become visible, so a searching receiver finds this unit and connects. Used when no receiver is remembered. */
void start_pairing()
{
    DEBUG_PRINT("Starting pairing\r\n");
    state = DW_BT_STATE_PAIRING;
    reconnect_attempts = 0;
    gap_inquiry_start(2);
    gap_discoverable_control(1);
}

// The receiver's private L2CAP channel (see link/dw_link_proto.h): one at a time. File scope so a HID disconnect can
// clear it too: left stale, the receiver's next channel would be turned down as "already open".
static uint16_t l2cap_cid = 0;
void hid_schedule_reconnect(void);

/* Call the remembered receiver. Success or failure arrives later as HID_SUBEVENT_CONNECTION_OPENED. */
void hid_try_reconnect()
{
    if (!found_last_host_addr) {
        DEBUG_PRINT("No previous host address available\r\n");
        start_pairing();
        return;
    }
    if (state == DW_BT_STATE_CONNECTED)
        return;

    DEBUG_PRINT("Trying reconnect to %s, attempt %d\r\n", bd_addr_to_str(host_addr), reconnect_attempts + 1);
    state = DW_BT_STATE_RECONNECTING;
    if (reconnect_attempts < DW_RECONNECT_ATTEMPTS)
        reconnect_attempts++;
    if (hid_device_connect(host_addr, &hid_cid) != ERROR_CODE_SUCCESS)
        hid_schedule_reconnect();           // could not even start (busy): try again later
}

void hid_reconnect_timer_handler(btstack_timer_source_t * ts)
{
    UNUSED(ts);
    hid_try_reconnect();
}

/* The first DW_RECONNECT_ATTEMPTS tries come quickly. After that the unit does not give up: it stays findable (so a
 * receiver that searches can pair it) AND keeps trying the receiver it knows every DW_RECONNECT_SLOW_MS. A receiver
 * with a controller already connected does not search, so without the retries a unit switched on later never got
 * back. */
void hid_schedule_reconnect(void)
{
    uint32_t delay;
    if (reconnect_attempts >= DW_RECONNECT_ATTEMPTS) {
        gap_discoverable_control(1);
        gap_connectable_control(1);
        delay = DW_RECONNECT_SLOW_MS;
    } else {
        delay = DW_RECONNECT_DELAY_MS + (reconnect_attempts * DW_RECONNECT_BACKOFF_MS);
    }
    DEBUG_PRINT("Reconnect scheduled in %lu ms\n", delay);
    btstack_run_loop_remove_timer(&reconnect_timer);
    btstack_run_loop_set_timer(&reconnect_timer, delay);
    btstack_run_loop_set_timer_handler(&reconnect_timer, &hid_reconnect_timer_handler);
    btstack_run_loop_add_timer(&reconnect_timer);
}

/**
 * Bluetooth events: the radio coming up, pairing, and the gamepad (HID) connection opening, closing or ready to send
 */
static void hci_hid_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t * packet, uint16_t packet_size)
{
    UNUSED(channel);
    UNUSED(packet_size);

    switch (packet_type)
    {
        case HCI_EVENT_PACKET:
            switch (hci_event_packet_get_type(packet))
            {
                case BTSTACK_EVENT_STATE:
                    // Immediately try to reconnect to the last saved bd_addr when btstack is ready
                    if (btstack_event_state_get_state(packet) == HCI_STATE_WORKING)
                    {
                        if (found_last_host_addr)
                        {
                            DEBUG_PRINT("BTstack working to %s\r\n", bd_addr_to_str(host_addr));
                            hid_schedule_reconnect();
                        }
                        else
                        {
                            DEBUG_PRINT("No stored host, starting in pairing mode\r\n");
                            start_pairing();
                        }
                    }
                    break;

                case HCI_EVENT_USER_CONFIRMATION_REQUEST:
                    // btstack autoaccepts SSP
                    break;

                case HCI_EVENT_CONNECTION_COMPLETE:
                    // not used atm
                    break;

                case HCI_EVENT_AUTHENTICATION_COMPLETE_EVENT:
                    if (hci_event_authentication_complete_get_status(packet) != ERROR_CODE_SUCCESS)
                    {
                        DEBUG_PRINT("Authentication failed, clearing stored key\r\n");
                        gap_drop_link_key_for_bd_addr(host_addr);
                    }
                    break;

                case HCI_EVENT_HID_META:
                    switch (hci_event_hid_meta_get_subevent_code(packet))
                    {
                        case HID_SUBEVENT_CONNECTION_OPENED:
                            DEBUG_PRINT("HID connection opened\n");
                            if (hid_subevent_connection_opened_get_status(packet) == ERROR_CODE_SUCCESS)
                            {
                                DEBUG_PRINT("HID connection success\r\n");
                                state = DW_BT_STATE_CONNECTED;
                                reconnect_attempts = 0;
                                btstack_run_loop_remove_timer(&reconnect_timer);

                                // get bd_addr and hid connection id
                                hid_subevent_connection_opened_get_bd_addr(packet, host_addr);
                                found_last_host_addr = true;
                                hid_cid = hid_subevent_connection_opened_get_hid_cid(packet);

                                // Save the bd_addr for a quick-connect later (written only if it is a different one)
                                if (dw_bt_tlv_set_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, host_addr))
                                    DEBUG_PRINT("Unable to save host bd_addr_t\r\n");

                                // send reports immediately
                                hid_device_request_can_send_now_event(hid_cid);
                                gap_discoverable_control(0);
                            }
                            else
                            {
                                switch (state)
                                {
                                    case DW_BT_STATE_RECONNECTING:
                                        DEBUG_PRINT("HID connection failed.. scheduling reconnect\r\n");
                                        hid_schedule_reconnect();
                                        break;
                                    case DW_BT_STATE_PAIRING:
                                        // Pairing attempt failed
                                        DEBUG_PRINT("HID connection failed during pairing attempt\r\n");
                                        break;
                                    default:
                                        break;
                                }
                            }
                            break;

                        /* Lost, or closed by the receiver: tidy up and start calling it again */
                        case HID_SUBEVENT_CONNECTION_CLOSED:
                            DEBUG_PRINT("HID disconnected\n");
                            hid_cid = 0;
                            btstack_run_loop_remove_timer(&idle_timer);
                            if (l2cap_cid)          // the receiver link goes with the connection, even if its close event is missed
                            {
                                l2cap_cid = 0;
                                dw_link_on_closed();
                            }
                            state = DW_BT_STATE_IDLE;
                            // Start reconnection attempts
                            reconnect_attempts = 0;
                            hid_schedule_reconnect();
                            break;
                        case HID_SUBEVENT_CAN_SEND_NOW:
                            // send a HID report and queue another (or wait, with no controller plugged in)
                            on_can_send_now();
                            break;
                        default:
                            break;
                    }
                    break;
                default:
                    break;
            }
            break;
        default:
            break;
    }
}

/**
 * The receiver's private channel (link/dw_link_proto.h): it opening and closing, its messages, and our turn to send.
 * Messages are told apart by length: 192 bytes is the VMU picture, anything else goes to dw_link.c, which checks it.
 */
static void l2cap_packet_handler (uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size){
    switch (packet_type)
    {
        case L2CAP_DATA_PACKET:
            if (channel != l2cap_cid)
                break;
            if (size == DW_LINK_VMU_BYTES)
            {
                // the VMU picture: to a real VMU in the controller, and to the screen
                mp_push_vmu_screen_data(mpb, packet, DW_LINK_VMU_BYTES);
                dw_screen_vmu(packet);
                dw_link_on_vmu(packet);
            }
            else
            {
                dw_link_on_data(packet, size);      // status from the receiver
            }
            break;

        case HCI_EVENT_PACKET:
            switch (hci_event_packet_get_type(packet))
            {
                case L2CAP_EVENT_INCOMING_CONNECTION:
                    /* one channel at a time */
                    if (l2cap_cid != 0)
                    {
                        l2cap_decline_connection(l2cap_event_incoming_connection_get_local_cid(packet));
                        break;
                    }
                    l2cap_cid = l2cap_event_incoming_connection_get_local_cid(packet);
                    l2cap_accept_connection(l2cap_cid);
                    break;

                case L2CAP_EVENT_CHANNEL_OPENED:
                    if (l2cap_event_channel_opened_get_local_cid(packet) != l2cap_cid)
                        break;
                    if (l2cap_event_channel_opened_get_status(packet) == ERROR_CODE_SUCCESS)
                    {
                        printf("L2CAP channel opened, cid 0x%02x\n", l2cap_cid);
                        dw_link_on_open(l2cap_cid);
                    }
                    else
                    {
                        DEBUG_PRINT("L2CAP connection failed\n");
                        l2cap_cid = 0;              // so the receiver can try again
                    }
                    break;

                case L2CAP_EVENT_CHANNEL_CLOSED:
                    if (l2cap_event_channel_closed_get_local_cid(packet) != l2cap_cid)
                        break;
                    DEBUG_PRINT("L2CAP channel closed\n");
                    l2cap_cid = 0;
                    dw_link_on_closed();
                    break;

                case L2CAP_EVENT_CAN_SEND_NOW:
                    if (l2cap_event_can_send_now_get_local_cid(packet) == l2cap_cid)
                        dw_link_on_can_send();
                    break;

                default:
                    break;
            }
            break;

        default:
            break;
    }
}

/**
 * Set up Bluetooth: what this device says it is, its services, and the event handlers; then switch the radio on.
 */
int dw_bt_init()
{
    dw_bt_tlv_init();
    if (dw_bt_tlv_get_tag(DW_TLV_TAG_LAST_CONNECTED_BTADDR, host_addr) > 0)
    {
        DEBUG_PRINT("Found saved bd_addr %s\r\n", bd_addr_to_str(host_addr));
        found_last_host_addr = true;
    }

    // GAP: how the unit appears to others. Hidden for now; made visible when pairing.
    gap_discoverable_control(0);
    gap_set_class_of_device(0x2508);    // 0x2508 is a generic gamepad
    gap_set_local_name(DW_CONTROLLER_NAME);  // name of the device
    gap_set_default_link_policy_settings(LM_LINK_POLICY_ENABLE_ROLE_SWITCH | LM_LINK_POLICY_ENABLE_SNIFF_MODE);
    gap_set_allow_role_switch(true);

    // L2CAP: the layer that carries channels over the connection
    l2cap_init();

    // SDP: the list of services other devices can ask for
    sdp_init();

    // HID
    hid_sdp_record_t hid_params = {
        .hid_device_subclass = 0x2508,  // 0x2508 is a gamepad
        .hid_country_code = 33,         // US
        .hid_virtual_cable = false,
        .hid_remote_wake = true,
        .hid_reconnect_initiate = true,
        .hid_normally_connectable = true,
        .hid_boot_device = false,
        .hid_ssr_host_max_latency = 0xFFFF,
        .hid_ssr_host_min_timeout = 0xFFFF,
        .hid_supervision_timeout = 3200,
        .hid_descriptor = DW_HID_DESCRIPTOR,
        .hid_descriptor_size = DW_HID_DESCRIPTOR_SIZE,
        .device_name = hid_device_name
    };

    // Describe the gamepad service, and add it to the list
    memset(hid_service_buffer, 0, sizeof(hid_service_buffer));
    hid_create_sdp_record(hid_service_buffer, sdp_create_service_record_handle(), &hid_params);
    btstack_assert(de_get_len(hid_service_buffer) <= sizeof(hid_service_buffer));
    sdp_register_service(hid_service_buffer);

    // Add VID/PID data to the SDP records
    device_id_create_sdp_record(device_id_sdp_service_buffer, sdp_create_service_record_handle(), DEVICE_ID_VENDOR_ID_SOURCE_BLUETOOTH, DW_VENDOR_ID, DW_PRODUCT_ID, 1);
    btstack_assert(de_get_len(device_id_sdp_service_buffer) <= sizeof(device_id_sdp_service_buffer));
    sdp_register_service(device_id_sdp_service_buffer);

    // HID init, add descriptor
    hid_device_init(HID_NO_BOOT_MODE, DW_HID_DESCRIPTOR_SIZE, DW_HID_DESCRIPTOR);

    // register for HCI and HID event callbacks
    hci_event_callback_registration.callback = &hci_hid_packet_handler;
    hci_add_event_handler(&hci_event_callback_registration);
    // HID
    hid_device_register_packet_handler(&hci_hid_packet_handler);

    // Register custom L2CAP channel for data exchange
    if (l2cap_register_service(&l2cap_packet_handler, DW_CUSTOM_L2CAP_PSM, DW_CUSTOM_L2CAP_MTU, gap_get_security_level()) != ERROR_CODE_SUCCESS)
    {
        printf("Failed to register custom L2CAP\r\n");
    }

    hci_power_control(HCI_POWER_ON);

    return 0;
}

dw_bt_connection_state_t dw_bt_connection_state()
{
    return state;
}