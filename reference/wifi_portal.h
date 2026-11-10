// Wi-Fi setup + firmware update (OTA) web portal for the front panel.
// Runs in its own FreeRTOS task on core 0, so loop() (core 1) can block in Modbus or the USB copy
// without freezing the web page. It does not use Modbus (UART2) at all.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Starts the portal task and returns at once. Safe to call more than once.
//   saved network  -> joins it (DHCP), http://tilt-loom.local, IP printed on Serial (UART0)
//   none / failed  -> also opens the setup access point "TilT-Loom-XXXX" (192.168.4.1)
void wifi_portal_start(void);

// Wi-Fi state for the Running page icon. Updated once a second by the portal task (core 0).
// One byte: safe to read from any task / core without a lock.
#define WIFI_STATE_OFF        0   // not joined, no setup AP (starting up, or reconnecting)
#define WIFI_STATE_SETUP_AP   1   // not joined, setup access point is on
#define WIFI_STATE_CONNECTED  2   // joined the saved network
uint8_t wifi_portal_state(void);
int wifi_portal_rssi(void);

#define WIFI_FW_STATE_UNKNOWN   0
#define WIFI_FW_STATE_PENDING   1
#define WIFI_FW_STATE_CONFIRMED 2
typedef struct {
	char build[32];
	char slot[16];
	uint8_t state;
} wifi_portal_firmware_t;
void wifi_portal_firmware_snapshot(wifi_portal_firmware_t *out);

#ifdef __cplusplus
}
#endif
