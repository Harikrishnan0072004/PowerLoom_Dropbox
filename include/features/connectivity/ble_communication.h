#pragma once

#include <stdbool.h>
#include "../../feature_macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize the optional BLE communication backend. */
bool ble_communication_init(void);
/** Process pending BLE communication work. */
void ble_communication_poll(void);

#ifdef __cplusplus
}
#endif
