#include "wifi_communication.h"

#include <Arduino.h>

#if DROPBOX_FEATURE_WIFI
#error "Wi-Fi requires a configured board backend and communication protocol"
#else
bool wifi_communication_init() {
  Serial.println("[Wi-Fi] unavailable: feature is disabled");
  return false;
}

void wifi_communication_poll() {}
#endif
