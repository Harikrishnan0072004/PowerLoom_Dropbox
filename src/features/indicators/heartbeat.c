#include "../../../include/features/indicators/heartbeat.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_HEARTBEAT
static uint32_t hb_last = 0;

void hb_pattern(uint16_t on_ms, uint16_t off_ms)
{
	uint32_t now = platform_millis();
	bool lit = platform_digital_read(HB_LED);
	uint32_t want = lit ? on_ms : off_ms;
	if ((uint32_t)(now - hb_last) >= want) {
		hb_last = now;
		platform_digital_write(HB_LED, !lit);
	}
}

void hb_blink(int times, int ms)
{
	for (int i = 0; i < times; i++) {
		platform_digital_write(HB_LED, true);
		platform_delay((uint32_t)ms);
		platform_digital_write(HB_LED, false);
		platform_delay((uint32_t)ms);
	}
}
#endif
