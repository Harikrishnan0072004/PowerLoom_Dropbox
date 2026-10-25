#include "../../../include/features/connectivity/wifi_communication.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_WIFI
bool wifi_communication_init(void)
{
	return platform_wifi_connect();
}

void wifi_communication_poll(void) {}
#else
bool wifi_communication_init(void)
{
	platform_log_line("[Wi-Fi] unavailable: feature is disabled");
	return false;
}

void wifi_communication_poll(void) {}
#endif
