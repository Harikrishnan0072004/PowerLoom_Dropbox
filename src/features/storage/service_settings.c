#include "../../../include/features/storage/service_settings.h"
#include "../../../include/features/storage/eeprom_storage.h"
#include "../../../include/platform_api.h"

#include <stddef.h>
#include <string.h>

#define SERVICE_SETTINGS_MAGIC 0x53564331UL /* "SVC1" */
#define SERVICE_SETTINGS_VERSION 1

const size_t service_settings_bytes = sizeof(ServiceSettings);

static ServiceSettings current;
static bool current_valid = false;

static uint32_t settings_checksum(const ServiceSettings *settings)
{
	const uint8_t *bytes = (const uint8_t *)settings;
	uint32_t hash = 2166136261UL;
	for (size_t i = 0; i < offsetof(ServiceSettings, checksum); i++) {
		hash ^= bytes[i];
		hash *= 16777619UL;
	}
	return hash;
}

size_t service_settings_addr(void)
{
#if DROPBOX_FEATURE_DESIGN_STORAGE
	return design_storage_bytes;
#else
	return 0;
#endif
}

static void settings_defaults(void)
{
	memset(&current, 0, sizeof(current));
	current.magic = SERVICE_SETTINGS_MAGIC;
	current.version = SERVICE_SETTINGS_VERSION;
	current.source = DESIGN_SOURCE_USER;
	current.pin = SERVICE_PIN_DEFAULT;
	current.checksum = settings_checksum(&current);
	current_valid = true;
}

static bool settings_save(void)
{
	current.magic = SERVICE_SETTINGS_MAGIC;
	current.version = SERVICE_SETTINGS_VERSION;
	current.checksum = settings_checksum(&current);

	board_storage_write(service_settings_addr(), &current, sizeof(current));
	if (!board_storage_commit()) {
		platform_log_line("[SERVICE] settings save FAILED");
		return false;
	}
	return true;
}

void service_settings_load(void)
{
	ServiceSettings stored;
	board_storage_read(service_settings_addr(), &stored, sizeof(stored));

	if (stored.magic != SERVICE_SETTINGS_MAGIC ||
	    stored.version != SERVICE_SETTINGS_VERSION ||
	    stored.source > DESIGN_SOURCE_FACTORY || stored.pin > 9999 ||
	    stored.checksum != settings_checksum(&stored)) {
		settings_defaults();
		platform_log_line(
		    "[SERVICE] no settings record; PIN 1234, source USER");
		return;
	}

	current = stored;
	current_valid = true;
	platform_log("[SERVICE] settings loaded (source %s)\n",
		     current.source == DESIGN_SOURCE_FACTORY ? "FACTORY" : "USER");
}

static bool settings_ready(void)
{
	if (!current_valid)
		service_settings_load();
	return current_valid;
}

uint16_t service_settings_pin(void)
{
	settings_ready();
	return current.pin;
}

uint8_t service_settings_design_source(void)
{
	settings_ready();
	return current.source;
}

bool service_settings_set_pin(uint16_t pin)
{
	if (pin > 9999)
		return false;
	settings_ready();
	current.pin = pin;
	return settings_save();
}

bool service_settings_set_design_source(uint8_t source)
{
	if (source > DESIGN_SOURCE_FACTORY)
		return false;
	settings_ready();
	if (current.source == source)
		return true;
	current.source = source;
	return settings_save();
}
