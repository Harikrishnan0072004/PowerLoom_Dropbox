#include "warp_sense.h"

#include <Arduino.h>

#if DROPBOX_FEATURE_WARP_SENSE
#error "Warp sensing requires configured board pins and sensor polarity"
#else
bool warp_sense_init() {
  Serial.println("[WARP] unavailable: feature is disabled");
  return false;
}

bool warp_sense_read(bool *active) {
  (void)active;
  return false;
}
#endif
