/**
 * @file config.h
 * @brief Centralized configuration macros and pin mappings for PowerLoom Dropbox firmware.
 */

#ifndef CONFIG_H
#define CONFIG_H

#pragma once

#include <cstdint>

/* ============================ HARDWARE CONFIG =========================== */
#define USE_LCD_16X2     1   // 1 = 16x2 LCD (lcd_16x2.h), 0 = 20x4 LCD
#define USE_RTC_STORAGE  1   // 1 = DS1307 RTC SRAM (rtc_storage.h), 0 = 24C32 EEPROM

#define ENCODER_SWITCH   18   
#define BREAK_SENSOR     19  

#define COIL_A           14
#define COIL_B           15

// BCD pins for box display
const uint8_t BCD_PINS[4] = { 22, 26, 27, 28 };   // A, B, C, D  (A = LSB)
#define BCD_BLANK        15

/* ============================ I2C & DISPLAY =========================== */
#define I2C_BUS          Wire1          // GP6/GP7 are i2c1, NOT i2c0
#define I2C_SDA          6
#define I2C_SCL          7
#define LCD_ADDR         0x27           // Default LCD I2C address

#if USE_RTC_STORAGE
 #define I2C_HZ          100000UL       // DS1307 max I2C clock is 100 kHz
 #define RTC_I2C_ADDR    0x68
#else
 #define I2C_HZ          400000UL
 #define EEPROM_I2C_ADDR 0x50
 #define EEPROM_PAGE_BYTES  32          // 24C32 page size
 #define EEPROM_TOTAL_BYTES 4096        // 24C32 = 32Kbit
#endif

#define LCD_BIT_RS       0x01
#define LCD_BIT_RW       0x02
#define LCD_BIT_EN       0x04
#define LCD_BIT_BL       0x08           // Backlight bit

#if USE_LCD_16X2 
 #define LCD_COLS        16
 #define LCD_ROWS        2
#else
 #define LCD_COLS        20
 #define LCD_ROWS        4
#endif

/* ============================ KEYPAD CONFIG =========================== */
#define KP_ROWS          4
#define KP_COLS          4
#define KEY_DEBOUNCE_MS     25
#define KEY_REPEAT_DELAY_MS 500
#define KEY_REPEAT_RATE_MS  120

/* ============================ TIMING & SAFETY ========================= */
#define LOOM_STOP_TIMEOUT_MS      2000
#define TIMEOUT                   60000
#define COIL_DISCHARGE_CONFIRM_MS 2000
#define COIL_MAX_ON_MS            5000UL

/* ============================ DESIGN STORAGE ========================== */
#define MAX_BLOCKS                500
#define MAX_PICKS_PER_BLOCK       9999
#define DESIGN_STORAGE_MAGIC      0x544C5431UL
#define DESIGN_STORAGE_VERSION    2

#endif // CONFIG_H
