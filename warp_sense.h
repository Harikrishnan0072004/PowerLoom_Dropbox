#pragma once

#include "feature_macros.h"

/** Initialize warp sensing; false means the sensor is unavailable. */
bool warp_sense_init();
/** Read warp state; false means no valid reading was available. */
bool warp_sense_read(bool *active);
