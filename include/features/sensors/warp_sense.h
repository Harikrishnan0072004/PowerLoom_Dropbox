#pragma once

#include <stdbool.h>
#include "../../feature_macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize warp sensing; false means the sensor is unavailable. */
bool warp_sense_init(void);
/** Read warp state; false means no valid reading was available. */
bool warp_sense_read(bool *active);

#ifdef __cplusplus
}
#endif
