#include "usb_mass_storage.h"

#if DROPBOX_FEATURE_USB_MASS_STORAGE
#error "USB mass storage requires a USB-capable board backend and design file format"
#else
bool usb_mass_storage_init() {
  Serial.println("[USB MSC] unavailable: feature is disabled");
  return false;
}

bool usb_design_save(const PatternBlock *blocks, size_t count) {
  (void)blocks;
  (void)count;
  Serial.println("[USB MSC] design save unavailable: feature is disabled");
  return false;
}

bool usb_design_load(PatternBlock *blocks, size_t capacity, size_t *count) {
  (void)blocks;
  (void)capacity;
  (void)count;
  Serial.println("[USB MSC] design load unavailable: feature is disabled");
  return false;
}
#endif
