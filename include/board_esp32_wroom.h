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
#define HB_LED 2

#define I2C_SDA 21
#define I2C_SCL 22
#define I2C_HZ 400000UL

static const uint8_t bcd_pins[4] = {13, 14, 16, 17};
static const uint8_t kp_row_pins[4] = {18, 19, 23, 27};
// GPIO5 is a strapping pin; leave keypad keys released while the module resets.
static const uint8_t kp_col_pins[4] = {4, 5, 32, 33};

/* TTP229 4x4 capacitive touch keypad, 2-wire serial mode.
 * Defaults to the first two matrix-row pins so the same header can carry
 * either keypad type. */
#define KP_TTP229_SDO_PIN 18
#define KP_TTP229_SCL_PIN 19
