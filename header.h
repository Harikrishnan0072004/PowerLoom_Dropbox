/**
 * @file header.h
 * @brief Centralized data structures, type definitions, external globals, and function prototypes
 * for PowerLoom Dropbox firmware, fully compatible with both C and C++ compilation units.
 */

#ifndef HEADER_H
#define HEADER_H

#pragma once

#ifdef __cplusplus
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <EEPROM.h>
#include <Wire.h>
#else
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#endif

#include "config.h"

#define DESIGN_STORAGE_MAGIC 0x544C5431UL
#define DESIGN_STORAGE_VERSION 2
#define COIL_DISCHARGE_CONFIRM_MS 2000
#define COIL_MAX_ON_MS 5000UL
#define ENCODER_SWITCH 18
#define BREAK_SENSOR 19

#define COIL_A 14
#define COIL_B 15

#define BCD_BLANK 15

/* ============================ I2C & DISPLAY =========================== */
#define I2C_BUS Wire1 // GP6/GP7 are i2c1, NOT i2c0
#define I2C_SDA 6
#define I2C_SCL 7
#define LCD_ADDR 0x27 // Default LCD I2C address

#if USE_RTC_STORAGE
#define I2C_HZ 100000UL // DS1307 max I2C clock is 100 kHz
#define RTC_I2C_ADDR 0x68
#else
#define I2C_HZ 400000UL
#define EEPROM_I2C_ADDR 0x50
#define EEPROM_PAGE_BYTES 32	// 24C32 page size
#define EEPROM_TOTAL_BYTES 4096 // 24C32 = 32Kbit
#endif

#define LCD_BIT_RS 0x01
#define LCD_BIT_RW 0x02
#define LCD_BIT_EN 0x04
#define LCD_BIT_BL 0x08 // Backlight bit

#define HB_LED LED_BUILTIN // GP25 on a Pico

#ifdef __cplusplus
extern "C"
{
#endif
	enum MachineState
	{
		ST_RUN
	};
	/* ============================ DATA STRUCTURES =========================== */

	typedef struct PatternBlock
	{
		uint16_t box : 2;
		uint16_t picks : 14;
	} PatternBlock;

	typedef struct PickEntry
	{
		uint32_t box : 3;	   // 1..4
		uint32_t set_pos : 14; // 1..9999
		uint32_t set_len : 14; // 1..9999
		uint32_t _reserved : 1;
	} PickEntry;

	typedef struct DesignStorage
	{
		uint32_t magic;
		uint16_t version;
		uint16_t count;
		PatternBlock blocks[MAX_BLOCKS];
		uint32_t checksum;
	} DesignStorage;

	typedef struct RunStateRecord
	{
		uint32_t magic;
		uint32_t seq;
		int32_t pick_index;
		long picks_woven;
		uint8_t state;
		uint8_t physical_box;
		uint8_t coil_charge;
		uint8_t _pad;
		uint32_t checksum;
	} RunStateRecord;

	/* ============================ EXTERNAL GLOBALS ========================== */
	extern PatternBlock design_blocks[MAX_BLOCKS];
	extern int block_count;
	extern int total_picks;
	extern int current_pick_index;
	extern long picks_woven;
	extern int physical_box;
	extern bool coil_charge;
	extern volatile bool loom_running;

	/* ============================ FUNCTION PROTOTYPES ======================= */
	void display_box_number(int box);
	void lcd_command(uint8_t cmd);
	void lcd_clear();
	void lcd_set_cursor(uint8_t col, uint8_t row);
	void lcd_print_line(uint8_t row, const char *str);
	void lcd_center_line(uint8_t row, const char *str);
	const char *box_label(int box);
	char keypad_get_key();
	void design_load_default();
	int design_total_picks();
	bool design_save_flash();
	bool design_load_flash();
	PickEntry get_pick(int pattern_index);
	int wrap_pick(int i);
	void design_print_serial();
#if !USE_LCD_16X2
	void ui_error(const char *msg);
#endif
	void mark_run_state_dirty();
	void update_outputs(int pattern_index);
	void i2c_scan();
	void bcd_init();
	void keypad_init();
	void run_menu();
	void boot_banner();
	void coil_pulse(uint8_t pin);
	void coil_release(uint8_t pin);
	void coil_apply_transition(int from_box, int to_box);
	void jog_pick(int delta);
	void jog_block(int delta_blocks);
	bool runstate_save();
	bool runstate_load_latest();

#ifdef __cplusplus
}
#endif

#endif // HEADER_H
