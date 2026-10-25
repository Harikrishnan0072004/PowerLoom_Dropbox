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
#define LCD_COLS 20
#define LCD_ROWS 4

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
