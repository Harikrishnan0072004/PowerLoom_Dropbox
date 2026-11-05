#include "../../../include/features/sensors/weft_sense.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_WEFT_SENSE
static bool ready;
static bool stable_active;
static bool raw_active;
static uint32_t raw_changed_ms;

static bool read_raw_active(void)
{
	/* Switch to GND with the internal pull-up: closed reads LOW. */
	return !platform_digital_read(WEFT_SENSE_PIN);
}

bool weft_sense_init(void)
{
	platform_pin_input(WEFT_SENSE_PIN, true);
	raw_active = read_raw_active();
	stable_active = raw_active;
	raw_changed_ms = platform_millis();
	ready = true;
	return true;
}

bool weft_sense_read(bool *active)
{
	if (!ready || active == NULL)
		return false;

	const bool raw = read_raw_active();
	const uint32_t now = platform_millis();

	if (raw != raw_active) {
		raw_active = raw;
		raw_changed_ms = now;
	} else if (stable_active != raw &&
		   (uint32_t)(now - raw_changed_ms) >= SENSE_DEBOUNCE_MS) {
		stable_active = raw;
	}

	*active = stable_active;
	return true;
}
#else
bool weft_sense_init(void)
{
	platform_log_line("[WEFT] unavailable: feature is disabled");
	return false;
}

bool weft_sense_read(bool *active)
{
	(void)active;
	return false;
}
#endif
