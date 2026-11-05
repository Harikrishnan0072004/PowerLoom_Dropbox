// Wi-Fi setup + firmware update (OTA) web portal for the front panel.
// Runs in its own FreeRTOS task on core 0, so loop() (core 1) can block in
// machine I/O without freezing the web page.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Starts the portal task and returns at once. Safe to call more than once.
//   saved network  -> joins it (DHCP), http://tilt-loom.local, IP on Serial
//   none / failed  -> also opens the setup access point "TilT-Loom-XXXX" (192.168.4.1)
// Returns false if the task could not be created.
bool wifi_portal_start(void);

// Wi-Fi state for any status page. Updated once a second by the portal task.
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

// True while an OTA image is being received. The machine loop stops scanning
// the keypad during that window so its GPIO traffic never overlaps a flash
// write. Bounded to 10 s after the last chunk so a dropped connection cannot
// freeze the keypad for good.
bool ota_upload_active(void);

#ifdef __cplusplus
}
#endif
