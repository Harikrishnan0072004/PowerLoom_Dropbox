#pragma once

#include "feature_macros.h"

/** Initialize the optional Wi-Fi communication backend. */
bool wifi_communication_init();
/** Process pending Wi-Fi communication work. */
void wifi_communication_poll();
