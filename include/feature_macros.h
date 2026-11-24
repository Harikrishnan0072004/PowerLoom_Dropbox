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
/* ARDUINO_ESP32S3_DEV comes from the compile command line, so it is visible
 * even in C translation units that include this header before Arduino.h. */
#if defined(ARDUINO_ESP32S3_DEV) || defined(CONFIG_IDF_TARGET_ESP32S3) ||      \
    defined(DROPBOX_BOARD_ESP32_S3)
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
#if defined(DROPBOX_BOARD_HAS_USB_MASS_STORAGE) &&                             \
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
#define RTC_I2C_ADDR 0x68

/* The run-state record lives in exactly one medium; both sides implement the
 * same API declared in include/features/storage/storage_api.h. */
#if DROPBOX_FEATURE_RUNSTATE_EEPROM && DROPBOX_FEATURE_RUNSTATE_RTC
#error                                                                         \
    "Run-state storage is either the external EEPROM or the RTC SRAM, not both"
#endif
#define DROPBOX_FEATURE_RUNSTATE_STORAGE                                       \
	(DROPBOX_FEATURE_RUNSTATE_EEPROM || DROPBOX_FEATURE_RUNSTATE_RTC)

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
/* The parallel pins are board wiring and live in the board header. */
#if !defined(LCD_PIN_RS) || !defined(LCD_PIN_E) || !defined(LCD_PIN_D4) ||     \
    !defined(LCD_PIN_D5) || !defined(LCD_PIN_D6) || !defined(LCD_PIN_D7)
#error                                                                         \
    "16x2 LCD pins are not defined for this board: add LCD_PIN_* to its board header"
#endif

#define DROPBOX_LCD_USES_PIN(p)                                                \
	((p) == LCD_PIN_RS || (p) == LCD_PIN_E || (p) == LCD_PIN_D4 ||         \
	 (p) == LCD_PIN_D5 || (p) == LCD_PIN_D6 || (p) == LCD_PIN_D7)

/* Refuse combinations that would drive one line from two places. */
#if DROPBOX_FEATURE_HEARTBEAT && DROPBOX_LCD_USES_PIN(HB_LED)
#error                                                                         \
    "16x2 LCD shares a pin with HB_LED: build with DROPBOX_FEATURE_HEARTBEAT=0"
#endif
#if DROPBOX_FEATURE_RUNSTATE_STORAGE && DROPBOX_LCD_USES_PIN(I2C_SDA)
#error "16x2 LCD shares a pin with I2C SDA: build with run-state storage off"
#endif
#else
#define LCD_COLS 20
#define LCD_ROWS 4
#endif

/* The S3 warp/weft inputs sit on the I2C pins, and the 20x4 LCD and the
 * run-state EEPROM both drive that bus. Refuse the combination instead of
 * silently breaking the sensor reads. */
#if defined(WARP_SENSE_PIN) &&                                                 \
    (DROPBOX_FEATURE_WARP_SENSE || DROPBOX_FEATURE_WEFT_SENSE) &&              \
    (DROPBOX_FEATURE_RUNSTATE_STORAGE ||                                       \
     (DROPBOX_FEATURE_LCD && !DROPBOX_LCD_16X2))
#error                                                                         \
    "Warp/weft sensors use the I2C pins: build with run-state storage off and the 16x2 LCD (or LCD=0)"
#endif

/* bcd_pins[] is an array, so this one stays a flag check: on every board
 * that wires a 16x2 today the BCD pins overlap the LCD lines. */
#if DROPBOX_LCD_16X2 && DROPBOX_FEATURE_BCD_DISPLAY
#error                                                                         \
    "16x2 LCD shares a pin with the BCD display: build with DROPBOX_FEATURE_BCD_DISPLAY=0"
#endif

/* The TTP229 backend is part of the keypad subsystem. */
#if DROPBOX_FEATURE_KEYPAD_TTP229
#undef DROPBOX_FEATURE_KEYPAD
#define DROPBOX_FEATURE_KEYPAD 1
#endif

#if DROPBOX_FEATURE_KEYPAD && DROPBOX_FEATURE_KEYPAD_TTP229
#if !defined(KP_TTP229_SDO_PIN) || !defined(KP_TTP229_SCL_PIN)
#error                                                                         \
    "TTP229 keypad enabled but KP_TTP229_SDO_PIN / KP_TTP229_SCL_PIN are not defined in the board header"
#endif
#endif

#define KP_ROWS 4
#define KP_COLS 4
#define KEY_DEBOUNCE_MS 25
/* Mechanical switch used in place of the IR yarn sensor; the IR needs none. */
#define SENSE_DEBOUNCE_MS 15
#define KEY_REPEAT_DELAY_MS 500
#define KEY_REPEAT_RATE_MS 120

#define SIMULATION_RPM 60

#define MAX_PICKS_PER_BLOCK 9999
/* Each pick costs 5 static bytes across the box and position tables. The
 * classic ESP32 keeps those tables in a 124 KB DRAM region: 9999 picks
 * overflow it, so it stops at 6000 and leaves ~14 KB for the rest of the
 * firmware. The S3 and RP2040 have room for the full range.
 *
 * Every board now caps a design at 500 blocks. The fixed v8 design record is
 * 1024 bytes. The cap also keeps four RAM block arrays affordable on the
 * classic board and fits the 16x2 display. */
#define MAX_BLOCKS 500
#if defined(ARDUINO_ARCH_RP2040) || defined(ARDUINO_ESP32S3_DEV) ||            \
    defined(CONFIG_IDF_TARGET_ESP32S3) || defined(DROPBOX_BOARD_ESP32_S3)
#define MAX_PICKS_TOTAL 99999
#else
#define MAX_PICKS_TOTAL 6000
#endif

#define DESIGN_STORAGE_MAGIC 0x544C5431UL
/* v4: the record size follows MAX_BLOCKS, which dropped to 500, so v3
 * records no longer fit. Only boards without NVS use this record; ESP32
 * targets store the compact record from design_record.h instead. */
#define DESIGN_STORAGE_VERSION 4
