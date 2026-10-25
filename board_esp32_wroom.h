#pragma once

#include "feature_macros.h"
#include <EEPROM.h>
#include <Wire.h>
#include <stddef.h>
#include <stdint.h>

#define SAFETY_SWITCH  34
#define ENCODER_SWITCH 35
#define COIL_A          25
#define COIL_B          26
#define HB_LED         LED_BUILTIN

#define I2C_BUS Wire
#define I2C_SDA 21
#define I2C_SCL 22
#define I2C_HZ  400000UL

static const uint8_t BCD_PINS[4] = { 13, 14, 16, 17 };
static const uint8_t KP_ROW_PINS[4] = { 18, 19, 23, 27 };
// GPIO5 is a strapping pin; leave keypad keys released while the module resets.
static const uint8_t KP_COL_PINS[4] = { 4, 5, 32, 33 };

/** Configure ESP32-WROOM outputs and switch inputs supplied with external pull-ups. */
inline void board_init_gpio() {
#if DROPBOX_FEATURE_HEARTBEAT
  pinMode(HB_LED, OUTPUT);
#endif
#if DROPBOX_FEATURE_COILS
  pinMode(COIL_A, OUTPUT);
  pinMode(COIL_B, OUTPUT);
#endif
#if DROPBOX_FEATURE_ENCODER_SENSOR
  pinMode(ENCODER_SWITCH, INPUT);
#endif
#if DROPBOX_FEATURE_SAFETY_SENSOR
  pinMode(SAFETY_SWITCH, INPUT);
#endif
}

/** Start the ESP32 primary I2C controller on GPIO21/GPIO22. */
inline bool board_i2c_init() {
  if (!I2C_BUS.begin(I2C_SDA, I2C_SCL, I2C_HZ)) {
    Serial.println("[I2C] ESP32 Wire.begin failed");
    return false;
  }
  return true;
}

/** Initialize ESP32 flash-backed EEPROM emulation and report failure. */
inline bool board_storage_init(size_t bytes) {
  return EEPROM.begin(bytes);
}
