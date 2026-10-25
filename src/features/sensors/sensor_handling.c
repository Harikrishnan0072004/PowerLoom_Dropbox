#include "../../../include/features/sensors/sensor_handling.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_ENCODER_SENSOR
bool sensor_encoder_is_high(void)
{
	return platform_digital_read(ENCODER_SWITCH);
}
#endif

#if DROPBOX_FEATURE_SAFETY_SENSOR
bool sensor_safety_is_active(void)
{
	return !platform_digital_read(SAFETY_SWITCH);
}
#endif
