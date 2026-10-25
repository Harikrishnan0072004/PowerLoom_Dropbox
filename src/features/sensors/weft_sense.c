#include "../../../include/features/sensors/weft_sense.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_WEFT_SENSE
#error "Weft sensing requires configured board pins and sensor polarity"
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
