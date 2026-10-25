#include "weft_sense.h"

#include <Arduino.h>

#if DROPBOX_FEATURE_WEFT_SENSE
#error "Weft sensing requires configured board pins and sensor polarity"
#else
bool weft_sense_init() {
  Serial.println("[WEFT] unavailable: feature is disabled");
  return false;
}

bool weft_sense_read(bool *active) {
  (void)active;
  return false;
}
#endif
