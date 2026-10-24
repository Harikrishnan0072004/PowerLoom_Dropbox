#pragma once

#if defined(ARDUINO_ARCH_RP2040)
#include "board_rp2040.h"
#elif defined(ARDUINO_ARCH_ESP32)
#include "board_esp32_wroom.h"
#else
#error "dropbox supports RP2040 and ESP32 Arduino cores only"
#endif
