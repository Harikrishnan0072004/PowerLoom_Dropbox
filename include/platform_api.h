#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void platform_log(const char *format, ...);
void platform_log_line(const char *message);
uint32_t platform_millis(void);
void platform_delay(uint32_t milliseconds);
void platform_delay_us(uint32_t microseconds);
void platform_pin_output(uint8_t pin);
void platform_pin_input(uint8_t pin, bool pullup);
bool platform_digital_read(uint8_t pin);
void platform_digital_write(uint8_t pin, bool high);

bool board_init_gpio(void);
void board_rs485_idle(void);
bool board_i2c_init(void);
bool board_storage_init(size_t bytes);
void board_storage_read(size_t address, void *data, size_t length);
void board_storage_write(size_t address, const void *data, size_t length);
bool board_storage_commit(void);
bool board_filesystem_init(void);
bool board_filesystem_exists(const char *path);
bool board_filesystem_read(const char *path, void *data, size_t capacity,
			   size_t *bytes_read);
bool board_filesystem_write(const char *path, const void *data,
			    size_t length);
bool board_filesystem_remove(const char *path);
bool platform_wifi_connect(void);

void platform_i2c_begin_transmission(uint8_t address);
size_t platform_i2c_write(uint8_t value);
size_t platform_i2c_write_bytes(const uint8_t *data, size_t length);
int platform_i2c_end_transmission(bool send_stop);
size_t platform_i2c_request_from(uint8_t address, size_t length);
int platform_i2c_read(void);
/* Diagnostic: reset the bus, free a stuck slave, re-init and ping. */
bool platform_i2c_recover_ping(uint8_t address);

#ifdef __cplusplus
}
#endif
