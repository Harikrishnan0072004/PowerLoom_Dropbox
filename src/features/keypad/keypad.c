/* Shared keypad debounce/repeat logic.
 * The physical scan is delegated to keypad_matrix.c or keypad_ttp229.c
 * depending on DROPBOX_FEATURE_KEYPAD_TTP229. */

#include "../../../include/features/keypad/keypad.h"
#include "../../../include/dropbox_state.h"
#include "../../../include/features/connectivity/wifi_portal.h"
#include "../../../include/features/diagnostics/log_flash.h"
#include "../../../include/platform_api.h"

const char keymap[KP_ROWS][KP_COLS] = {{'1', '2', '3', '4'},
					 {'5', '6', '7', '8'},
					 {'9', '0', '*', 'L'},
					 {'B', 'R', '#', 'A'}};

#if DROPBOX_FEATURE_KEYPAD

static char keypad_scan_raw(void)
{
	if (ota_upload_active())
		return 0;

#if DROPBOX_FEATURE_KEYPAD_TTP229
	return keypad_ttp229_scan_raw();
#else
	return keypad_matrix_scan_raw();
#endif
}

char keypad_read(bool allow_repeat)
{
	static char stable = 0;
	static char candidate = 0;
	static uint32_t settle_at = 0;
	static uint32_t next_repeat = 0;

	if (!flash_log_scan_lock())
		return 0;

	char now = keypad_scan_raw();
	flash_log_scan_unlock();

	uint32_t t = millis();

	if (now != candidate) {
		candidate = now;
		settle_at = t + KEY_DEBOUNCE_MS;
		return 0;
	}
	if ((int32_t)(t - settle_at) < 0)
		return 0;

	if (candidate != stable) {
		stable = candidate;
		if (stable != 0) {
			next_repeat = t + KEY_REPEAT_DELAY_MS;
			platform_log("[KEY] '%c' pressed  (state=%d)\n", stable,
				     machine_state);
			return stable;
		}
		return 0;
	}

	if (allow_repeat && stable != 0 && (int32_t)(t - next_repeat) >= 0) {
		next_repeat = t + KEY_REPEAT_RATE_MS;
		platform_log("[KEY] '%c' repeat   (state=%d)\n", stable,
			     machine_state);
		return stable;
	}
	return 0;
}

#else /* DROPBOX_FEATURE_KEYPAD */

char keypad_read(bool allow_repeat)
{
	(void)allow_repeat;
	return 0;
}

#endif /* DROPBOX_FEATURE_KEYPAD */

void keypad_init(void)
{
#if DROPBOX_FEATURE_KEYPAD
#if DROPBOX_FEATURE_KEYPAD_TTP229
	keypad_ttp229_init();
#else
	keypad_matrix_init();
#endif
#endif
}

char keypad_get_key(void)
{
	return keypad_read(false);
}

char keypad_get_key_repeat(void)
{
	return keypad_read(true);
}

char keypad_wait_key(void)
{
	char k;
	while ((k = keypad_get_key()) == 0) {
		delay(1);
	}
	return k;
}
