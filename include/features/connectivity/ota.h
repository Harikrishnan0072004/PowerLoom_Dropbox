#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Check for and install a signed firmware update on ESP32. */
bool ota_update(void);
/** Confirm a pending OTA image after application initialization. */
bool ota_confirm_boot(void);

#ifdef __cplusplus
}
#endif
