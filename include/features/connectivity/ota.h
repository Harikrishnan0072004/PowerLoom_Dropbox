#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Confirm a pending OTA image after the application has run successfully. */
bool ota_confirm_boot(void);

#ifdef __cplusplus
}
#endif
