#pragma once
/* Minimal Arduino stand-in for host unit tests of src/app/design_entry.cpp. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Print {
	virtual ~Print() {}
	virtual size_t write(uint8_t) = 0;
	virtual size_t write(const uint8_t *, size_t) = 0;
	void println(const char *) {}
	void printf(const char *, ...) {}
};

struct HardwareSerial : Print {
	void begin(unsigned long) {}
	void flush() {}
	size_t write(uint8_t) override { return 1; }
	size_t write(const uint8_t *, size_t n) override { return n; }
};

extern HardwareSerial Serial;
uint32_t millis(void);
void delay(uint32_t ms);
