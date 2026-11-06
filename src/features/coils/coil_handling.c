#include "../../../include/features/coils/coil_handling.h"
#include "../../../include/platform_api.h"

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
		coil_release(COIL_A);
	if (coil_b_energized)
		coil_release(COIL_B);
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
	} else if (lo == BOX_3 && hi == BOX_4) {
		pulse_a = true;
	} else if (lo == BOX_1 && hi == BOX_3) {
		pulse_b = true;
	} else if (lo == BOX_2 && hi == BOX_4) {
		pulse_b = true;
	} else if (lo == BOX_2 && hi == BOX_3) {
		pulse_a = true;
		pulse_b = true;
	} else if (lo == BOX_1 && hi == BOX_4) {
		pulse_a = true;
		pulse_b = true;
	}

	if (pulse_a && !coil_a_energized)
		coil_pulse(COIL_A);
	else if (!pulse_a && coil_a_energized)
		coil_release(COIL_A);
	if (pulse_b && !coil_b_energized)
		coil_pulse(COIL_B);
	else if (!pulse_b && coil_b_energized)
		coil_release(COIL_B);
	coil_a_energized = pulse_a;
	coil_b_energized = pulse_b;
	return (pulse_a ? 1 : 0) | (pulse_b ? 2 : 0);
}
#endif
