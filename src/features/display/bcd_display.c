#include "../../../include/features/display/bcd_display.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_BCD_DISPLAY
void bcd_init(void)
{
	for (int i = 0; i < 4; i++)
		platform_pin_output(bcd_pins[i]);
	for (int i = 0; i < 4; i++) {
		platform_digital_write(bcd_pins[i], (BCD_BLANK >> i) & 1);
	}
}

void display_box_number(int box)
{
	const int code = (box >= 0 && box <= 9) ? box : BCD_BLANK;
	for (int i = 0; i < 4; i++) {
		platform_digital_write(bcd_pins[i], (code >> i) & 1);
	}
}
#endif
