/* TTP229 4x4 capacitive touch keypad driver, 2-wire serial mode.
 *
 * Reads a 16-key TTP229 module over SDO (data out) and SCL (clock).
 * Bit 0 is K1 (top-left), bit 15 is K16 (bottom-right) on the common
 * left-to-right, top-to-bottom modules. A low bit means the key is touched.
 *
 * Only compiled when DROPBOX_FEATURE_KEYPAD and DROPBOX_FEATURE_KEYPAD_TTP229
 * are both set. */

#include "../../../include/features/keypad/keypad.h"

#if DROPBOX_FEATURE_KEYPAD && DROPBOX_FEATURE_KEYPAD_TTP229

void keypad_ttp229_init(void)
{
	/* Internal pull-up keeps SDO high when the chip releases the line. */
	pinMode(KP_TTP229_SDO_PIN, INPUT_PULLUP);
	pinMode(KP_TTP229_SCL_PIN, OUTPUT);
	digitalWrite(KP_TTP229_SCL_PIN, HIGH);
}

static uint16_t ttp229_read_keys(void)
{
	uint16_t keys = 0;

	for (int i = 0; i < 16; i++) {
		digitalWrite(KP_TTP229_SCL_PIN, LOW);
		delayMicroseconds(10);
		if (digitalRead(KP_TTP229_SDO_PIN) == LOW)
			keys |= (1u << i);
		digitalWrite(KP_TTP229_SCL_PIN, HIGH);
		delayMicroseconds(10);
	}
	/* Let the chip finish the frame before the next poll. */
	delay(2);
	return keys;
}

char keypad_ttp229_scan_raw(void)
{
	uint16_t keys = ttp229_read_keys();

	for (int i = 0; i < 16; i++) {
		if (!(keys & (1u << i)))
			continue;
		int r = i / KP_COLS;
		int c = i % KP_COLS;
		return keymap[r][c];
	}
	return 0;
}

#endif /* DROPBOX_FEATURE_KEYPAD && DROPBOX_FEATURE_KEYPAD_TTP229 */
