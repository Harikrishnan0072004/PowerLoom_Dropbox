#pragma once

#include "dropbox_state.h"

#if DROPBOX_FEATURE_ENCODER_SENSOR
/** Return true when the encoder input is electrically high. */
bool sensor_encoder_is_high();
#else
/** Report a low input when encoder sensing is disabled. */
inline bool sensor_encoder_is_high() { return false; }
#endif

#if DROPBOX_FEATURE_SAFETY_SENSOR
/** Return true when the safety input is electrically active-low. */
bool sensor_safety_is_active();
#else
/** Report an inactive input when safety sensing is disabled. */
inline bool sensor_safety_is_active() { return false; }
#endif
