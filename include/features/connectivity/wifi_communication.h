#pragma once

#include <stdbool.h>
#include "../../feature_macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize the optional Wi-Fi communication backend. */
bool wifi_communication_init(void);
/** Process pending Wi-Fi communication work. */
void wifi_communication_poll(void);

#ifdef __cplusplus
}
#endif
