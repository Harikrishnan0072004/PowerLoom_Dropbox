#pragma once

#include "feature_macros.h"
#include <stddef.h>
#include <stdint.h>

#define SAFETY_SWITCH  34
#define ENCODER_SWITCH 35
#define COIL_A          25
#define COIL_B          26
#define LED_A           COIL_A
#define LED_B           COIL_B
#define HB_LED          2

#define I2C_SDA 21
#define I2C_SCL 22
#define I2C_HZ  400000UL

static const uint8_t BCD_PINS[4] = {13, 14, 16, 17};
static const uint8_t KP_ROW_PINS[4] = {18, 19, 23, 27};
// GPIO5 is a strapping pin; leave keypad keys released while the module resets.
static const uint8_t KP_COL_PINS[4] = {4, 5, 32, 33};
