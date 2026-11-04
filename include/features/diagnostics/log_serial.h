#pragma once

#include <Arduino.h>

#include "log_buffer.h"

/* Mirrors everything printed through the sketch's Serial object into the web
 * log ring, so /logs shows exactly what the USB terminal shows. */
class LogSerial : public Print {
public:
	void begin(unsigned long baud)
	{
		::Serial.begin(baud);
	}

	void flush()
	{
		::Serial.flush();
	}

#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
	void setTxTimeoutMs(uint32_t ms)
	{
		::Serial.setTxTimeoutMs(ms);
	}
#endif

	size_t write(uint8_t c) override
	{
		log_buffer_write_n((const char *)&c, 1);
		return ::Serial.write(c);
	}

	size_t write(const uint8_t *buffer, size_t size) override
	{
		log_buffer_write_n((const char *)buffer, size);
		return ::Serial.write(buffer, size);
	}
};

static LogSerial logSerial;
