/* Matrix keypad driver: 4 rows and 4 columns scanned actively.
 * Only compiled when DROPBOX_FEATURE_KEYPAD is set and
 * DROPBOX_FEATURE_KEYPAD_TTP229 is not. */

#include "../../../include/features/keypad/keypad.h"

#if DROPBOX_FEATURE_KEYPAD && !DROPBOX_FEATURE_KEYPAD_TTP229

void keypad_matrix_init(void)
{
	for (int r = 0; r < KP_ROWS; r++) {
		pinMode(kp_row_pins[r], OUTPUT);
		digitalWrite(kp_row_pins[r], LOW);
		pinMode(kp_row_pins[r], INPUT);
	}
	for (int c = 0; c < KP_COLS; c++)
		pinMode(kp_col_pins[c], INPUT_PULLUP);
}

char keypad_matrix_scan_raw(void)
{
	for (int r = 0; r < KP_ROWS; r++) {
		pinMode(kp_row_pins[r], OUTPUT);
		delayMicroseconds(5);
		for (int c = 0; c < KP_COLS; c++) {
			if (digitalRead(kp_col_pins[c]) == LOW) {
				pinMode(kp_row_pins[r], INPUT);
				return keymap[r][c];
			}
		}
		pinMode(kp_row_pins[r], INPUT);
	}
	return 0;
}

#endif /* DROPBOX_FEATURE_KEYPAD && !DROPBOX_FEATURE_KEYPAD_TTP229 */
