#pragma once

#include "feature_macros.h"

/** Initialize weft sensing; false means the sensor is unavailable. */
bool weft_sense_init();
/** Read weft state; false means no valid reading was available. */
bool weft_sense_read(bool *active);
