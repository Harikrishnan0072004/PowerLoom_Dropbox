#include "sensor_handling.h"

#if DROPBOX_FEATURE_ENCODER_SENSOR
/** Return true when the encoder input is electrically high. */
bool sensor_encoder_is_high() {
  return digitalRead(ENCODER_SWITCH) == HIGH;
}
#endif

#if DROPBOX_FEATURE_SAFETY_SENSOR
/** Return true when the safety input is electrically active-low. */
bool sensor_safety_is_active() {
  return digitalRead(SAFETY_SWITCH) == LOW;
}
#endif
