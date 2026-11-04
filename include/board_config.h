#pragma once

#if defined(ARDUINO_ARCH_RP2040)
#include "board_rp2040.h"
#elif defined(ARDUINO_ARCH_ESP32)
#if defined(ARDUINO_ESP32S3_DEV) || defined(CONFIG_IDF_TARGET_ESP32S3) || \
	defined(DROPBOX_BOARD_ESP32_S3)
#include "board_esp32_s3_wroom1.h"
#else
#include "board_esp32_wroom.h"
#endif
#else
#error "dropbox supports RP2040, ESP32, and ESP32-S3 Arduino targets only"
#endif
