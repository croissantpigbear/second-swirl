#pragma once

// Core 1's whole job: starts the wireless chip and Bluetooth, then runs the service loop. Never returns.
void bt_init(void);

// Left over from MapleSyrup: not defined anywhere (bt_init() does it all).
void bt_run(void);

#include <stdbool.h>
#include <stdint.h>

// For the screen: whether the receiver is searching for new controllers, and how much of the pairing-button window
// (GP22 tap) is left (0 = closed). Updated four times a second.
bool     bt_searching(void);
uint32_t bt_pair_window_left_ms(void);
