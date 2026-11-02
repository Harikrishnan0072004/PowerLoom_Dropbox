#pragma once

#include <stddef.h>
#include <stdint.h>

#define DROPBOX_BOARD_HAS_WIFI 1
#define DROPBOX_BOARD_HAS_BLE 0
#define DROPBOX_BOARD_HAS_OTA 1
#define DROPBOX_BOARD_HAS_USB_MASS_STORAGE 0
#define DROPBOX_BOARD_HAS_WARP_SENSE 0
#define DROPBOX_BOARD_HAS_WEFT_SENSE 0

#define SAFETY_SWITCH 6
#define ENCODER_SWITCH 7
#define COIL_A 12
#define COIL_B 11
#define LED_A COIL_A
#define LED_B COIL_B
#define HB_LED 10

#define I2C_SDA 8
#define I2C_SCL 9
#define I2C_HZ 100000UL

/* RS485 module UART side: TX is the ESP output, RX is the module output. */
#define RS485_TX_PIN 17
#define RS485_RX_PIN 16

static const uint8_t bcd_pins[4] = {13, 14, 42, 48};
static const uint8_t kp_row_pins[4] = {47, 18, 5, 4};
static const uint8_t kp_col_pins[4] = {38, 39, 3, 15};

//byte pin_rows[ROW_NUM] = {47, 18, 5, 4};
//byte pin_column[COLUMN_NUM] = {38, 39, 3, 15};

// Pins you can’t use19 and 20: USB D-/D+.
// 0, EN, 43 and 44 (TXD0/RXD0): programming and boot. IO0 is also a strapping pin.
// 35, 36, 37: NC on the module, and 26-32 aren’t exposed.
// 45 and 46: strapping pins. Usable as outputs, but avoid them for switches.