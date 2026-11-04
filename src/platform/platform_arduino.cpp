#include <Arduino.h>
#include <EEPROM.h>
#include <LittleFS.h>
#include <Wire.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../include/feature_macros.h"
#include "../../include/board_config.h"
#include "../../include/platform_api.h"
#include "../../include/features/diagnostics/log_buffer.h"

#if defined(ARDUINO_ARCH_ESP32) && DROPBOX_FEATURE_OTA
#include <WiFi.h>

#include "../../include/ota_config.h"
#endif

#if defined(ARDUINO_ARCH_RP2040)
#define PLATFORM_I2C_BUS Wire1
#elif defined(ARDUINO_ARCH_ESP32)
#define PLATFORM_I2C_BUS Wire
#else
#error "dropbox supports RP2040 and ESP32 Arduino cores only"
#endif

extern "C" {

void platform_log(const char *format, ...)
{
	char message[256];
	va_list args;
	va_start(args, format);
	vsnprintf(message, sizeof(message), format, args);
	va_end(args);
	Serial.print(message);
	log_buffer_write(message);
}

void platform_log_line(const char *message)
{
	Serial.println(message);
	log_buffer_write(message);
	log_buffer_write("\n");
}

uint32_t platform_millis(void)
{
	return millis();
}

void platform_delay(uint32_t milliseconds)
{
	delay(milliseconds);
}

void platform_delay_us(uint32_t microseconds)
{
	delayMicroseconds(microseconds);
}

void platform_pin_output(uint8_t pin)
{
	pinMode(pin, OUTPUT);
}

void platform_pin_input(uint8_t pin, bool pullup)
{
	pinMode(pin, pullup ? INPUT_PULLUP : INPUT);
}

bool platform_digital_read(uint8_t pin)
{
	return digitalRead(pin) == HIGH;
}

void platform_digital_write(uint8_t pin, bool high)
{
	digitalWrite(pin, high ? HIGH : LOW);
}

bool board_init_gpio(void)
{
#if DROPBOX_FEATURE_HEARTBEAT
	platform_pin_output(HB_LED);
#endif
#if DROPBOX_FEATURE_COILS
	platform_pin_output(COIL_A);
	platform_pin_output(COIL_B);
#endif
#if DROPBOX_FEATURE_ENCODER_SENSOR
#if defined(ARDUINO_ARCH_RP2040)
	platform_pin_input(ENCODER_SWITCH, true);
#else
	platform_pin_input(ENCODER_SWITCH, false);
#endif
#endif
#if DROPBOX_FEATURE_SAFETY_SENSOR
#if defined(ARDUINO_ARCH_RP2040)
	platform_pin_input(SAFETY_SWITCH, true);
#else
	platform_pin_input(SAFETY_SWITCH, false);
#endif
#endif
	return true;
}

/* Hold the RS485 TTL side low so the module's idle LED stays dark.
 * Skipped on the 16x2 build: pins 16/17 belong to the parallel LCD. */
void board_rs485_idle(void)
{
#if !DROPBOX_LCD_16X2
#if defined(RS485_TX_PIN) && defined(RS485_RX_PIN)
	pinMode(RS485_TX_PIN, OUTPUT);
	digitalWrite(RS485_TX_PIN, LOW);
	pinMode(RS485_RX_PIN, INPUT);
#endif
#endif
}

bool board_i2c_init(void)
{
#if defined(ARDUINO_ARCH_RP2040)
	bool ok_sda = PLATFORM_I2C_BUS.setSDA(I2C_SDA);
	bool ok_scl = PLATFORM_I2C_BUS.setSCL(I2C_SCL);
	if (!ok_sda || !ok_scl) {
		platform_log(
		    "[I2C] BAD PIN: SDA %s, SCL %s -- wrong bus object?\n",
		    ok_sda ? "ok" : "REJECTED", ok_scl ? "ok" : "REJECTED");
	}
	PLATFORM_I2C_BUS.begin();
	PLATFORM_I2C_BUS.setClock(I2C_HZ);
	return ok_sda && ok_scl;
#else
	if (!PLATFORM_I2C_BUS.begin(I2C_SDA, I2C_SCL, I2C_HZ)) {
		platform_log_line("[I2C] ESP32 Wire.begin failed");
		return false;
	}
	return true;
#endif
}

bool board_storage_init(size_t bytes)
{
#if defined(ARDUINO_ARCH_RP2040)
	EEPROM.begin(bytes);
	return true;
#else
	return EEPROM.begin(bytes);
#endif
}

void board_storage_read(size_t address, void *data, size_t length)
{
	uint8_t *bytes = (uint8_t *)data;
	for (size_t i = 0; i < length; i++) {
		bytes[i] = EEPROM.read(address + i);
	}
}

void board_storage_write(size_t address, const void *data, size_t length)
{
	const uint8_t *bytes = (const uint8_t *)data;
	for (size_t i = 0; i < length; i++) {
		EEPROM.write(address + i, bytes[i]);
	}
}

bool board_storage_commit(void)
{
	return EEPROM.commit();
}

static bool filesystem_mounted;

bool board_filesystem_init(void)
{
	if (filesystem_mounted)
		return true;

#if defined(ARDUINO_ARCH_RP2040)
	LittleFSConfig config(false);
	if (!LittleFS.setConfig(config)) {
		platform_log_line("[FILESYSTEM] Could not disable auto-format");
		return false;
	}
	filesystem_mounted = LittleFS.begin();
#else
	filesystem_mounted =
	    LittleFS.begin(false, "/littlefs", 10, "littlefs");
#endif
	if (!filesystem_mounted)
		platform_log_line("[FILESYSTEM] LittleFS mount failed");
	return filesystem_mounted;
}

bool board_filesystem_exists(const char *path)
{
	return filesystem_mounted && path != NULL && LittleFS.exists(path);
}

bool board_filesystem_read(const char *path, void *data, size_t capacity,
			   size_t *bytes_read)
{
	if (bytes_read != NULL)
		*bytes_read = 0;
	if (!filesystem_mounted || path == NULL || bytes_read == NULL ||
	    (capacity > 0 && data == NULL))
		return false;

	File file = LittleFS.open(path, "r");
	if (!file)
		return false;
	size_t file_size = file.size();
	if (file_size > capacity) {
		file.close();
		return false;
	}

	size_t count = file_size == 0
			       ? 0
			       : (size_t)file.read((uint8_t *)data, file_size);
	file.close();
	if (count != file_size)
		return false;
	*bytes_read = count;
	return true;
}

bool board_filesystem_write(const char *path, const void *data,
			    size_t length)
{
	if (!filesystem_mounted || path == NULL ||
	    (length > 0 && data == NULL))
		return false;

	File file = LittleFS.open(path, "w");
	if (!file)
		return false;
	size_t written = length == 0
				 ? 0
				 : file.write((const uint8_t *)data, length);
	file.flush();
	file.close();
	return written == length;
}

bool board_filesystem_remove(const char *path)
{
	return filesystem_mounted && path != NULL && LittleFS.remove(path);
}

void platform_i2c_begin_transmission(uint8_t address)
{
	PLATFORM_I2C_BUS.beginTransmission(address);
}

size_t platform_i2c_write(uint8_t value)
{
	return PLATFORM_I2C_BUS.write(value);
}

size_t platform_i2c_write_bytes(const uint8_t *data, size_t length)
{
	return PLATFORM_I2C_BUS.write(data, length);
}

int platform_i2c_end_transmission(bool send_stop)
{
	return PLATFORM_I2C_BUS.endTransmission(send_stop);
}

size_t platform_i2c_request_from(uint8_t address, size_t length)
{
	return PLATFORM_I2C_BUS.requestFrom(address, (uint8_t)length);
}

int platform_i2c_read(void)
{
	return PLATFORM_I2C_BUS.read();
}

bool platform_i2c_recover_ping(uint8_t address)
{
	PLATFORM_I2C_BUS.end();

	/* 9 clocks release a slave that is holding SDA low */
	pinMode(I2C_SDA, INPUT_PULLUP);
	pinMode(I2C_SCL, OUTPUT);
	for (int i = 0; i < 9; i++) {
		digitalWrite(I2C_SCL, LOW);
		delayMicroseconds(5);
		digitalWrite(I2C_SCL, HIGH);
		delayMicroseconds(5);
	}
	pinMode(I2C_SDA, INPUT_PULLUP);

	if (!board_i2c_init()) {
		return false;
	}

	PLATFORM_I2C_BUS.beginTransmission(address);
	return PLATFORM_I2C_BUS.endTransmission() == 0;
}

bool platform_wifi_connect(void)
{
#if defined(ARDUINO_ARCH_ESP32) && DROPBOX_FEATURE_OTA
	if (WiFi.status() == WL_CONNECTED)
		return true;

	WiFi.mode(WIFI_STA);
	WiFi.begin(DROPBOX_OTA_WIFI_SSID, DROPBOX_OTA_WIFI_PASSWORD);
	uint32_t started = millis();
	while (WiFi.status() != WL_CONNECTED &&
	       (uint32_t)(millis() - started) < 30000) {
		delay(100);
	}

	if (WiFi.status() != WL_CONNECTED) {
		platform_log_line("[OTA] Wi-Fi connection failed");
		return false;
	}
	return true;
#else
	platform_log_line("[Wi-Fi] no configured backend");
	return false;
#endif
}

}
