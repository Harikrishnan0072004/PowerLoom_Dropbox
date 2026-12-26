/**
 * @file config.h
 * @brief Centralized configuration macros and pin mappings for PowerLoom Dropbox firmware.
 */

#ifndef CONFIG_H
#define CONFIG_H

#pragma once

#include <cstdint>

/* ============================ HARDWARE CONFIG =========================== */
#define USE_LCD_16X2 1	  // 1 = 16x2 LCD (lcd_16x2.h), 0 = 20x4 LCD
#define USE_RTC_STORAGE 1 // 1 = DS1307 RTC SRAM (rtc_storage.h), 0 = 24C32 EEPROM

#if USE_LCD_16X2
#define LCD_COLS 16
#define LCD_ROWS 2
#else
#define LCD_COLS 20
#define LCD_ROWS 4
#endif

#define I2C_SCANNER_ENABLED 1 // 1 = scan I2C bus at startup and print addresses to Serial
/* ============================ KEYPAD CONFIG =========================== */
#define KP_ROWS 4
#define KP_COLS 4
#define KEY_DEBOUNCE_MS 25
#define KEY_REPEAT_DELAY_MS 500
#define KEY_REPEAT_RATE_MS 120

/* ============================ TIMING & SAFETY ========================= */
#define LOOM_STOP_TIMEOUT_MS 2000
#define TIMEOUT 60000
#define COIL_DISCHARGE_CONFIRM_MS 2000
#define COIL_MAX_ON_MS 5000UL

/* ============================ DESIGN STORAGE ========================== */
#define MAX_BLOCKS 500
#define MAX_PICKS_PER_BLOCK 9999
#define DESIGN_STORAGE_MAGIC 0x544C5431UL
#define DESIGN_STORAGE_VERSION 2

#endif // CONFIG_H
