#pragma once

#include <stdbool.h>
#include "../../feature_macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize weft sensing; false means the sensor is unavailable. */
bool weft_sense_init(void);
/** Read weft state; false means no valid reading was available. */
bool weft_sense_read(bool *active);

#ifdef __cplusplus
}
#endif
