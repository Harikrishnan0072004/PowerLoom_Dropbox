/**
 * @file pins.h
 * @brief Centralized hardware pin mappings and signal definitions for PowerLoom Dropbox firmware.
 */

#ifndef PINS_H
#define PINS_H

#pragma once

#ifdef __cplusplus
#include <cstdint>
#else
#include <stdint.h>
#endif

#include "config.h"

/* ============================ GPIO PIN MAPPINGS ========================= */

// Encoder and Break Sensors
#define COIL_CONTROL_SENSOR 18
#define BREAK_SENSOR 19

// Actuator Coils
#define COIL_A 14
#define COIL_B 15

// BCD Display Pins (A, B, C, D where A = LSB)
#define BCD_PIN_A 22
#define BCD_PIN_B 26
#define BCD_PIN_C 27
#define BCD_PIN_D 28

static const uint8_t bcd_pins[4] = {BCD_PIN_A, BCD_PIN_B, BCD_PIN_C, BCD_PIN_D};

// I2C Bus Pins
#define I2C_SDA 6
#define I2C_SCL 7

// Keypad row pins
#define KP_ROW_1_PIN 13
#define KP_ROW_2_PIN 11
#define KP_ROW_3_PIN 9
#define KP_ROW_4_PIN 8

// Keypad column pins
#define KP_COL_1_PIN 20
#define KP_COL_2_PIN 21
#define KP_COL_3_PIN 12
#define KP_COL_4_PIN 10

static const uint8_t kp_row_pins[KP_ROWS] = {
	KP_ROW_1_PIN,
	KP_ROW_2_PIN,
	KP_ROW_3_PIN,
	KP_ROW_4_PIN};

static const uint8_t kp_col_pins[KP_COLS] = {
	KP_COL_1_PIN,
	KP_COL_2_PIN,
	KP_COL_3_PIN,
	KP_COL_4_PIN};

#endif // PINS_H
