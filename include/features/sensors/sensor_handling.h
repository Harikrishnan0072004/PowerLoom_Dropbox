#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FEATURE_ENCODER_SENSOR
/** Return true when the encoder input is electrically high. */
bool sensor_encoder_is_high(void);
#else
/** Report a low input when encoder sensing is disabled. */
inline bool sensor_encoder_is_high(void)
{
	return false;
}
#endif

#if DROPBOX_FEATURE_SAFETY_SENSOR
/** Return true when the safety input is electrically active-low. */
bool sensor_safety_is_active(void);
#else
/** Report an inactive input when safety sensing is disabled. */
inline bool sensor_safety_is_active(void)
{
	return false;
}
#endif

#ifdef __cplusplus
}
#endif
