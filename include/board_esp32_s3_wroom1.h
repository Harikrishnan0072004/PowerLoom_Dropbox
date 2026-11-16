#pragma once

#include <stddef.h>
#include <stdint.h>

#define DROPBOX_BOARD_HAS_WIFI 1
#define DROPBOX_BOARD_HAS_BLE 0
#define DROPBOX_BOARD_HAS_OTA 1
#define DROPBOX_BOARD_HAS_USB_MASS_STORAGE 0
#define DROPBOX_BOARD_HAS_WARP_SENSE 1
#define DROPBOX_BOARD_HAS_WEFT_SENSE 1

#define SAFETY_SWITCH 6
#define ENCODER_SWITCH 44//7
/* Warp/weft yarn sensors. GPIO 8/9 are the I2C pins, so the run-state EEPROM
 * and the I2C 20x4 LCD must be off in any build that enables these. */
#define WARP_SENSE_PIN 8
#define WEFT_SENSE_PIN 9
#define COIL_A 12
#define COIL_B 11
#define HB_LED 10

#define I2C_SDA 8
#define I2C_SCL 9
#define I2C_HZ 100000UL

/* 16x2 parallel LCD (4-bit). RS/E share the header with RS485 RX/TX,
 * D4 with HB_LED and D6 with a BCD pin, so those features must be off
 * when DROPBOX_LCD_16X2=1. D7 is on IO43 (UART0 TX), which keeps the
 * I2C pins 8/9 free. */
#define LCD_PIN_RS 16
#define LCD_PIN_E  17
#define LCD_PIN_D4 10
#define LCD_PIN_D5 21
#define LCD_PIN_D6 14
#define LCD_PIN_D7 43

/* RS485 module UART side: TX is the ESP output, RX is the module output. */
#define RS485_TX_PIN 17
#define RS485_RX_PIN 16

static const uint8_t bcd_pins[4] = {13, 14, 42, 48};
static const uint8_t kp_row_pins[4] = {47, 18, 5, 4};
static const uint8_t kp_col_pins[4] = {38, 39, 3, 15};

/* TTP229 4x4 capacitive touch keypad, 2-wire serial mode.
 * Reuses matrix keypad row pins; when DROPBOX_FEATURE_KEYPAD_TTP229 is set
 * the matrix driver is not compiled, so these GPIOs are free.
 * Wiring matches reference/ttp229_touch.ino: GPIO 4 = SCL, GPIO 5 = SDO. */
#define KP_TTP229_SDO_PIN 5
#define KP_TTP229_SCL_PIN 4

//byte pin_rows[ROW_NUM] = {47, 18, 5, 4};
//byte pin_column[COLUMN_NUM] = {38, 39, 3, 15};

// Pins you can’t use19 and 20: USB D-/D+.
// 0, EN, 43 and 44 (TXD0/RXD0): programming and boot. IO0 is also a strapping pin.
// 35, 36, 37: NC on the module, and 26-32 aren’t exposed.
// 45 and 46: strapping pins. Usable as outputs, but avoid them for switches.
/*LCD pin	Connect to
1 VSS	GND
2 VDD	5V
3 V0	Middle pin of a 10k pot (the other pins go to 5V and GND)
4 RS	IO16
5 RW	GND
6 E	IO17
7 to 10 D0 to D3	Not connected
11 D4	IO10
12 D5	IO21
13 D6	IO14
14 D7	IO43
15 A	5V through about 100 Ω
16 K	GND
LCD pin	Signal	ESP32-S3
4	RS	IO16
6	E	IO17
11	D4	IO10
12	D5	IO21
13	D6	IO14
14	D7	IO43


*/
