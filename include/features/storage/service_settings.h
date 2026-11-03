#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DESIGN_SOURCE_USER 0
#define DESIGN_SOURCE_FACTORY 1

#define SERVICE_PIN_DEFAULT 1234

typedef struct ServiceSettings {
	uint32_t magic;
	uint8_t version;
	uint8_t source;
	uint16_t pin;
	uint32_t checksum;
} ServiceSettings;

/** Bytes occupied by the settings record. */
extern const size_t service_settings_bytes;
/** Start address of the settings record, placed after the stored design. */
size_t service_settings_addr(void);
/** Read the record; invalid or missing data falls back to the defaults. */
void service_settings_load(void);
/** Current service PIN (defaults to 1234 until changed). */
uint16_t service_settings_pin(void);
/** Persist a new service PIN. Returns false when the write fails. */
bool service_settings_set_pin(uint16_t pin);
/** Which design the machine boots with: user-stored or in-code default. */
uint8_t service_settings_design_source(void);
/** Persist the design source. Returns false when the write fails. */
bool service_settings_set_design_source(uint8_t source);

#ifdef __cplusplus
}
#endif
