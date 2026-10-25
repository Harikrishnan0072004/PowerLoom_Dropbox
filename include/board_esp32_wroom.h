#pragma once

#include <stddef.h>
#include <stdint.h>

#define DROPBOX_BOARD_HAS_WIFI 1
#define DROPBOX_BOARD_HAS_BLE 0
#define DROPBOX_BOARD_HAS_OTA 1
#define DROPBOX_BOARD_HAS_USB_MASS_STORAGE 0
#define DROPBOX_BOARD_HAS_WARP_SENSE 0
#define DROPBOX_BOARD_HAS_WEFT_SENSE 0

#define SAFETY_SWITCH 34
#define ENCODER_SWITCH 35
#define COIL_A 25
#define COIL_B 26
#define LED_A COIL_A
#define LED_B COIL_B
#define HB_LED 2

#define I2C_SDA 21
#define I2C_SCL 22
#define I2C_HZ 400000UL

static const uint8_t bcd_pins[4] = {13, 14, 16, 17};
static const uint8_t kp_row_pins[4] = {18, 19, 23, 27};
// GPIO5 is a strapping pin; leave keypad keys released while the module resets.
static const uint8_t kp_col_pins[4] = {4, 5, 32, 33};
