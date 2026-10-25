#pragma once

#include "feature_macros.h"
#include <EEPROM.h>
#include <Wire.h>
#include <stddef.h>
#include <stdint.h>

#define SAFETY_SWITCH  19
#define ENCODER_SWITCH 18
#define LED_A          14
#define LED_B          15
#define HB_LED         LED_BUILTIN

#define I2C_BUS Wire1
#define I2C_SDA 6
#define I2C_SCL 7
#define I2C_HZ  400000UL

static const uint8_t BCD_PINS[4] = { 22, 26, 27, 28 };
static const uint8_t KP_ROW_PINS[4] = { 13, 11, 9, 8 };
static const uint8_t KP_COL_PINS[4] = { 20, 21, 12, 10 };

/** Configure RP2040 outputs and the internally pulled-up opto-isolated inputs. */
inline void board_init_gpio() {
#if DROPBOX_FEATURE_HEARTBEAT
  pinMode(HB_LED, OUTPUT);
#endif
#if DROPBOX_FEATURE_COILS
  pinMode(LED_A, OUTPUT);
  pinMode(LED_B, OUTPUT);
#endif
#if DROPBOX_FEATURE_ENCODER_SENSOR
  pinMode(ENCODER_SWITCH, INPUT_PULLUP);
#endif
#if DROPBOX_FEATURE_SAFETY_SENSOR
  pinMode(SAFETY_SWITCH, INPUT_PULLUP);
#endif
}

/** Route and start I2C1 on the RP2040 carrier's GP6/GP7 pins. */
inline bool board_i2c_init() {
  bool ok_sda = I2C_BUS.setSDA(I2C_SDA);
  bool ok_scl = I2C_BUS.setSCL(I2C_SCL);
  if (!ok_sda || !ok_scl) {
    Serial.printf("[I2C] BAD PIN: SDA %s, SCL %s -- wrong bus object?\n",
                  ok_sda ? "ok" : "REJECTED", ok_scl ? "ok" : "REJECTED");
  }
  I2C_BUS.begin();
  I2C_BUS.setClock(I2C_HZ);
  return ok_sda && ok_scl;
}

/** Initialize the RP2040 flash-backed EEPROM emulation. */
inline bool board_storage_init(size_t bytes) {
  EEPROM.begin(bytes);
  return true;
}
