#include "../../../include/features/connectivity/wifi_communication.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_WIFI
#error "Wi-Fi requires a configured board backend and communication protocol"
#else
bool wifi_communication_init(void)
{
	platform_log_line("[Wi-Fi] unavailable: feature is disabled");
	return false;
}

void wifi_communication_poll(void) {}
#endif
