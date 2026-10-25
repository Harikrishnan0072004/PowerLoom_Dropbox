#pragma once

#include "feature_macros.h"
#include <stddef.h>
#include <stdint.h>

#define SAFETY_SWITCH  19
#define ENCODER_SWITCH 18
#define LED_A          14
#define LED_B          15
#define HB_LED         25

#define I2C_SDA 6
#define I2C_SCL 7
#define I2C_HZ  400000UL

static const uint8_t BCD_PINS[4] = {22, 26, 27, 28};
static const uint8_t KP_ROW_PINS[4] = {13, 11, 9, 8};
static const uint8_t KP_COL_PINS[4] = {20, 21, 12, 10};
