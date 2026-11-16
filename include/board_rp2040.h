#pragma once

#include <stddef.h>
#include <stdint.h>

#define DROPBOX_BOARD_HAS_WIFI 0
#define DROPBOX_BOARD_HAS_BLE 0
#define DROPBOX_BOARD_HAS_OTA 0
#define DROPBOX_BOARD_HAS_USB_MASS_STORAGE 0
#define DROPBOX_BOARD_HAS_WARP_SENSE 0
#define DROPBOX_BOARD_HAS_WEFT_SENSE 0

#define SAFETY_SWITCH 19
#define ENCODER_SWITCH 18
#define COIL_A 14
#define COIL_B 15
#define HB_LED 25

#define I2C_SDA 6
#define I2C_SCL 7
#define I2C_HZ 400000UL

static const uint8_t bcd_pins[4] = {22, 26, 27, 28};
static const uint8_t kp_row_pins[4] = {13, 11, 9, 8};
static const uint8_t kp_col_pins[4] = {20, 21, 12, 10};

/* TTP229 4x4 capacitive touch keypad, 2-wire serial mode.
 * Defaults to the first two matrix-row pins so the same header can carry
 * either keypad type. */
#define KP_TTP229_SDO_PIN 13
#define KP_TTP229_SCL_PIN 11
