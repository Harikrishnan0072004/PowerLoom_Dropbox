#include "../../../include/features/connectivity/ble_communication.h"
#include "../../../include/platform_api.h"

#if DROPBOX_FEATURE_BLE
#error "BLE requires a configured board backend and communication protocol"
#else
bool ble_communication_init(void)
{
	platform_log_line("[BLE] unavailable: feature is disabled");
	return false;
}

void ble_communication_poll(void) {}
#endif
