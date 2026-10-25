#include "../../../include/features/sensors/warp_sense.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_WARP_SENSE
#error "Warp sensing requires configured board pins and sensor polarity"
#else
bool warp_sense_init(void)
{
	platform_log_line("[WARP] unavailable: feature is disabled");
	return false;
}

bool warp_sense_read(bool *active)
{
	(void)active;
	return false;
}
#endif
