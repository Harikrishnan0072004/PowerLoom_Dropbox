#pragma once

#include "feature_macros.h"

/** Initialize the optional BLE communication backend. */
bool ble_communication_init();
/** Process pending BLE communication work. */
void ble_communication_poll();
