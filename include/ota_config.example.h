#pragma once

#define DROPBOX_OTA_CURRENT_VERSION "1.0.0"
#define DROPBOX_OTA_WIFI_SSID "replace-with-device-wifi-ssid"
#define DROPBOX_OTA_WIFI_PASSWORD "replace-with-device-wifi-password"
#define DROPBOX_OTA_MANIFEST_URL "https://updates.example.com/dropbox/manifest.txt"

#define DROPBOX_OTA_ROOT_CA_PEM \
	"-----BEGIN CERTIFICATE-----\n" \
	"replace-with-your-server-root-ca\n" \
	"-----END CERTIFICATE-----\n"

#define DROPBOX_OTA_PUBLIC_KEY_PEM \
	"-----BEGIN PUBLIC KEY-----\n" \
	"replace-with-your-ecdsa-p256-public-key\n" \
	"-----END PUBLIC KEY-----\n"
