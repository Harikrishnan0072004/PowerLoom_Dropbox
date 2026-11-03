#pragma once

#define DROPBOX_MODEL_BASIC_DROPBOX 1
#define DROPBOX_MODEL_ADVANCED_DROPBOX 2
#define DROPBOX_MODEL_LATEST_DROPBOX 3

#ifndef DROPBOX_MODEL
#define DROPBOX_MODEL DROPBOX_MODEL_BASIC_DROPBOX
#endif

#if DROPBOX_MODEL == DROPBOX_MODEL_BASIC_DROPBOX
#include "../models/basic_dropbox.h"
#elif DROPBOX_MODEL == DROPBOX_MODEL_ADVANCED_DROPBOX
#include "../models/advanced_dropbox.h"
#elif DROPBOX_MODEL == DROPBOX_MODEL_LATEST_DROPBOX
#include "../models/latest_dropbox.h"
#else
#error "Unsupported DROPBOX_MODEL; select basic, advanced, or latest Dropbox"
#endif

#if defined(ARDUINO_ARCH_RP2040)
#include "board_rp2040.h"
#elif defined(ARDUINO_ARCH_ESP32)
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(DROPBOX_BOARD_ESP32_S3)
#include "board_esp32_s3_wroom1.h"
#else
#include "board_esp32_wroom.h"
#endif
#endif

#if defined(DROPBOX_BOARD_HAS_WIFI) && !DROPBOX_BOARD_HAS_WIFI
#undef DROPBOX_FEATURE_WIFI
#define DROPBOX_FEATURE_WIFI 0
#endif
#if defined(DROPBOX_BOARD_HAS_BLE) && !DROPBOX_BOARD_HAS_BLE
#undef DROPBOX_FEATURE_BLE
#define DROPBOX_FEATURE_BLE 0
#endif
#if defined(DROPBOX_BOARD_HAS_OTA) && !DROPBOX_BOARD_HAS_OTA
#undef DROPBOX_FEATURE_OTA
#define DROPBOX_FEATURE_OTA 0
#endif
#if defined(DROPBOX_BOARD_HAS_USB_MASS_STORAGE) && \
	!DROPBOX_BOARD_HAS_USB_MASS_STORAGE
#undef DROPBOX_FEATURE_USB_MASS_STORAGE
#define DROPBOX_FEATURE_USB_MASS_STORAGE 0
#endif
#if defined(DROPBOX_BOARD_HAS_WARP_SENSE) && !DROPBOX_BOARD_HAS_WARP_SENSE
#undef DROPBOX_FEATURE_WARP_SENSE
#define DROPBOX_FEATURE_WARP_SENSE 0
#endif
#if defined(DROPBOX_BOARD_HAS_WEFT_SENSE) && !DROPBOX_BOARD_HAS_WEFT_SENSE
#undef DROPBOX_FEATURE_WEFT_SENSE
#define DROPBOX_FEATURE_WEFT_SENSE 0
#endif

#include "product_config.h"

#define BCD_BLANK 15
#define LCD_ADDR 0x27
#define EEPROM_I2C_ADDR 0x50
#define EEPROM_PAGE_BYTES 32
#define EEPROM_TOTAL_BYTES 4096

#define LCD_BIT_RS 0x01
#define LCD_BIT_RW 0x02
#define LCD_BIT_EN 0x04
#define LCD_BIT_BL 0x08
/* 0 = 20x4 display (default), 1 = 16x2 JHD 16x2A. */
#ifndef DROPBOX_LCD_16X2
#define DROPBOX_LCD_16X2 0
#endif
#if DROPBOX_LCD_16X2
#define LCD_COLS 16
#define LCD_ROWS 2
/* Parallel 4-bit wiring (reference/lcd_16x2.ino); override at build time. */
#ifndef LCD_PIN_RS
#define LCD_PIN_RS 16
#endif
#ifndef LCD_PIN_E
#define LCD_PIN_E 17
#endif
#ifndef LCD_PIN_D4
#define LCD_PIN_D4 10
#endif
#ifndef LCD_PIN_D5
#define LCD_PIN_D5 21
#endif
#ifndef LCD_PIN_D6
#define LCD_PIN_D6 14
#endif
#ifndef LCD_PIN_D7
#define LCD_PIN_D7 8
#endif
#else
#define LCD_COLS 20
#define LCD_ROWS 4
#endif

/* The 16x2 reference wiring shares pins with other features, so refuse
 * to build a configuration that would drive the LCD lines twice.
 * DESIGN_STORAGE is safe: it uses internal flash emulation, not I2C. */
#if DROPBOX_LCD_16X2 && DROPBOX_FEATURE_RUNSTATE_EEPROM
#error "16x2 LCD uses GPIO8 (I2C SDA): build with DROPBOX_FEATURE_RUNSTATE_EEPROM=0"
#endif
#if DROPBOX_LCD_16X2 && DROPBOX_FEATURE_BCD_DISPLAY
#error "16x2 LCD uses GPIO14: build with DROPBOX_FEATURE_BCD_DISPLAY=0"
#endif
#if DROPBOX_LCD_16X2 && DROPBOX_FEATURE_HEARTBEAT
#error "16x2 LCD uses GPIO10: build with DROPBOX_FEATURE_HEARTBEAT=0"
#endif

#define KP_ROWS 4
#define KP_COLS 4
#define KEY_DEBOUNCE_MS 25
#define KEY_REPEAT_DELAY_MS 500
#define KEY_REPEAT_RATE_MS 120

#define SIMULATION_RPM 60

#define MAX_BLOCKS 100
#define MAX_PICKS_TOTAL 512
#define MAX_PICKS_PER_BLOCK 999

#define DESIGN_STORAGE_MAGIC 0x544C5431UL
#define DESIGN_STORAGE_VERSION 1
