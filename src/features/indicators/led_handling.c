#include "../../../include/features/indicators/led_handling.h"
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

#if DROPBOX_FEATURE_COILS
static bool coil_a_energized = false;
static bool coil_b_energized = false;

void coil_pulse(uint8_t pin)
{
	platform_digital_write(pin, true);
}

void coil_release(uint8_t pin)
{
	platform_digital_write(pin, false);
}

int coil_release_active(void)
{
	const int released = (coil_a_energized ? 1 : 0) | (coil_b_energized ? 2 : 0);
	if (coil_a_energized)
		coil_release(LED_A);
	if (coil_b_energized)
		coil_release(LED_B);
	coil_a_energized = false;
	coil_b_energized = false;
	return released;
}

int coil_apply_transition(int from_box, int to_box)
{
	const int lo = from_box < to_box ? from_box : to_box;
	const int hi = from_box < to_box ? to_box : from_box;
	bool pulse_a = false;
	bool pulse_b = false;

	if (lo == BOX_1 && hi == BOX_2) {
		pulse_a = true;
	} else if (lo == BOX_2 && hi == BOX_3) {
		pulse_a = true;
		pulse_b = true;
	} else if (lo == BOX_3 && hi == BOX_4) {
		pulse_b = true;
	}

	if (pulse_a && !coil_a_energized)
		coil_pulse(LED_A);
	else if (!pulse_a && coil_a_energized)
		coil_release(LED_A);
	if (pulse_b && !coil_b_energized)
		coil_pulse(LED_B);
	else if (!pulse_b && coil_b_energized)
		coil_release(LED_B);
	coil_a_energized = pulse_a;
	coil_b_energized = pulse_b;
	return (pulse_a ? 1 : 0) | (pulse_b ? 2 : 0);
}
#endif
