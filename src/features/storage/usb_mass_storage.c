#include "../../../include/features/storage/usb_mass_storage.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_USB_MASS_STORAGE
#error                                                                         \
    "USB mass storage requires a USB-capable board backend and design file format"
#else
bool usb_mass_storage_init(void)
{
	platform_log_line("[USB MSC] unavailable: feature is disabled");
	return false;
}

bool usb_design_save(const PatternBlock *blocks, size_t count)
{
	(void)blocks;
	(void)count;
	platform_log_line(
	    "[USB MSC] design save unavailable: feature is disabled");
	return false;
}

bool usb_design_load(PatternBlock *blocks, size_t capacity, size_t *count)
{
	(void)blocks;
	(void)capacity;
	(void)count;
	platform_log_line(
	    "[USB MSC] design load unavailable: feature is disabled");
	return false;
}
#endif
