#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Confirm a pending OTA image after the application has run successfully. */
bool ota_confirm_boot(void);
/** True when the running image was just installed by OTA and is awaiting confirmation. */
bool ota_booted_from_update(void);
#ifdef __cplusplus
}
#endif
