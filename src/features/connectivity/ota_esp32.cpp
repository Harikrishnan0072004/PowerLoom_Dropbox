#include "../../../include/features/connectivity/ota.h"
#include "../../../include/feature_macros.h"
#include "../../../include/board_config.h"
#include "../../../include/firmware_version.h"
#include "../../../include/platform_api.h"

#if defined(ARDUINO_ARCH_ESP32) && DROPBOX_FEATURE_OTA
#include <Arduino.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>
#include <mbedtls/md.h>
#include <mbedtls/pk.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../include/ota_config.h"

#if !DROPBOX_FEATURE_ENCODER_SENSOR
#error "OTA requires an encoder input to verify the machine is stopped"
#endif

struct OtaManifest {
	char version[32];
	char url[256];
	char sha256[65];
	char signature[192];
	size_t image_size;
};

static bool machine_encoder_is_stable(uint32_t duration_ms)
{
	const bool initial_state = digitalRead(ENCODER_SWITCH) == HIGH;
	const uint32_t started = millis();

	while ((uint32_t)(millis() - started) < duration_ms) {
		if ((digitalRead(ENCODER_SWITCH) == HIGH) != initial_state)
			return false;
#if DROPBOX_FEATURE_SAFETY_SENSOR
		if (digitalRead(SAFETY_SWITCH) == LOW)
			return false;
#endif
		delay(20);
	}
	return true;
}

static bool parse_manifest(const String &contents, OtaManifest *manifest)
{
	bool have_version = false;
	bool have_url = false;
	bool have_size = false;
	bool have_sha256 = false;
	bool have_signature = false;
	size_t cursor = 0;

	while (cursor < contents.length()) {
		size_t end = contents.indexOf('\n', cursor);
		if (end == (size_t)-1)
			end = contents.length();
		String line = contents.substring(cursor, end);
		line.trim();
		cursor = end + 1;
		if (line.length() == 0 || line[0] == '#')
			continue;

		int separator = line.indexOf('=');
		if (separator <= 0)
			return false;
		String key = line.substring(0, separator);
		String value = line.substring(separator + 1);
		if (value.length() == 0)
			return false;

		if (key == "version" && !have_version &&
		    value.length() < sizeof(manifest->version)) {
			strlcpy(manifest->version, value.c_str(),
				sizeof(manifest->version));
			have_version = true;
		} else if (key == "url" && !have_url &&
			   value.length() < sizeof(manifest->url)) {
			strlcpy(manifest->url, value.c_str(),
				sizeof(manifest->url));
			have_url = true;
		} else if (key == "size" && !have_size) {
			char *tail = NULL;
			unsigned long parsed = strtoul(value.c_str(), &tail, 10);
			if (tail == value.c_str() || *tail != '\0' || parsed == 0)
				return false;
			manifest->image_size = (size_t)parsed;
			have_size = true;
		} else if (key == "sha256" && !have_sha256 &&
			   value.length() == 64) {
			value.toLowerCase();
			strlcpy(manifest->sha256, value.c_str(),
				sizeof(manifest->sha256));
			have_sha256 = true;
		} else if (key == "signature" && !have_signature &&
			   value.length() < sizeof(manifest->signature)) {
			strlcpy(manifest->signature, value.c_str(),
				sizeof(manifest->signature));
			have_signature = true;
		} else {
			return false;
		}
	}

	return have_version && have_url && have_size && have_sha256 &&
	       have_signature && strncmp(manifest->url, "https://", 8) == 0;
}

static bool version_is_newer(const char *candidate, const char *current)
{
	unsigned int candidate_major;
	unsigned int candidate_minor;
	unsigned int candidate_patch;
	unsigned int current_major;
	unsigned int current_minor;
	unsigned int current_patch;
	char trailing;

	if (sscanf(candidate, "%u.%u.%u%c", &candidate_major,
		   &candidate_minor, &candidate_patch, &trailing) != 3 ||
	    sscanf(current, "%u.%u.%u%c", &current_major, &current_minor,
		   &current_patch, &trailing) != 3)
		return false;

	if (candidate_major != current_major)
		return candidate_major > current_major;
	if (candidate_minor != current_minor)
		return candidate_minor > current_minor;
	return candidate_patch > current_patch;
}

static int hex_nibble(char digit)
{
	if (digit >= '0' && digit <= '9')
		return digit - '0';
	if (digit >= 'a' && digit <= 'f')
		return digit - 'a' + 10;
	return -1;
}

static bool parse_sha256(const char *hex, unsigned char digest[32])
{
	for (size_t i = 0; i < 32; i++) {
		int high = hex_nibble(hex[i * 2]);
		int low = hex_nibble(hex[i * 2 + 1]);
		if (high < 0 || low < 0)
			return false;
		digest[i] = (unsigned char)((high << 4) | low);
	}
	return hex[64] == '\0';
}

static bool verify_manifest_signature(const OtaManifest *manifest,
				      const unsigned char *signature,
				      size_t signature_length)
{
	char canonical[640];
	int canonical_length = snprintf(
		canonical, sizeof(canonical),
		"version=%s\nurl=%s\nsize=%lu\nsha256=%s\n", manifest->version,
		manifest->url, (unsigned long)manifest->image_size,
		manifest->sha256);
	if (canonical_length <= 0 ||
	    (size_t)canonical_length >= sizeof(canonical))
		return false;

	const mbedtls_md_info_t *md_info =
		mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	unsigned char digest[32];
	if (md_info == NULL ||
	    mbedtls_md(md_info, (const unsigned char *)canonical,
		       (size_t)canonical_length, digest) != 0)
		return false;

	mbedtls_pk_context public_key;
	mbedtls_pk_init(&public_key);
	int result = mbedtls_pk_parse_public_key(
		&public_key,
		(const unsigned char *)DROPBOX_OTA_PUBLIC_KEY_PEM,
		strlen(DROPBOX_OTA_PUBLIC_KEY_PEM) + 1);
	if (result == 0 &&
	    (!mbedtls_pk_can_do(&public_key, MBEDTLS_PK_ECDSA) ||
	     mbedtls_pk_get_bitlen(&public_key) != 256))
		result = -1;
	if (result == 0)
		result = mbedtls_pk_verify(&public_key, MBEDTLS_MD_SHA256, digest,
					   sizeof(digest), signature,
					   signature_length);
	mbedtls_pk_free(&public_key);
	return result == 0;
}

static bool fetch_manifest(WiFiClientSecure *client,
			   OtaManifest *manifest)
{
	if (strncmp(DROPBOX_OTA_MANIFEST_URL, "https://", 8) != 0)
		return false;

	HTTPClient http;
	http.setConnectTimeout(10000);
	http.setTimeout(10000);
	http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
	if (!http.begin(*client, DROPBOX_OTA_MANIFEST_URL))
		return false;

	int status = http.GET();
	int32_t content_length = http.getSize();
	if (status != HTTP_CODE_OK || content_length <= 0 ||
	    content_length > 2048) {
		http.end();
		return false;
	}

	String contents = http.getString();
	http.end();
	return contents.length() == (size_t)content_length &&
	       parse_manifest(contents, manifest);
}

static bool apply_firmware(WiFiClientSecure *client,
			   const OtaManifest *manifest,
			   const unsigned char expected_digest[32])
{
	const esp_partition_t *update_partition =
		esp_ota_get_next_update_partition(NULL);
	if (update_partition == NULL ||
	    manifest->image_size > update_partition->size)
		return false;

	HTTPClient http;
	http.setConnectTimeout(10000);
	http.setTimeout(5000);
	http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
	if (!http.begin(*client, manifest->url))
		return false;

	int status = http.GET();
	int32_t content_length = http.getSize();
	if (status != HTTP_CODE_OK ||
	    content_length != (int32_t)manifest->image_size ||
	    !Update.begin(manifest->image_size, U_FLASH)) {
		http.end();
		return false;
	}

	mbedtls_md_context_t hash_context;
	mbedtls_md_init(&hash_context);
	const mbedtls_md_info_t *md_info =
		mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	bool hash_ready =
		md_info != NULL &&
		mbedtls_md_setup(&hash_context, md_info, 0) == 0 &&
		mbedtls_md_starts(&hash_context) == 0;
	if (!hash_ready) {
		mbedtls_md_free(&hash_context);
		Update.abort();
		http.end();
		return false;
	}

	Stream *stream = http.getStreamPtr();
	unsigned char buffer[1024];
	size_t received = 0;
	bool success = true;
	while (received < manifest->image_size) {
		if (!machine_encoder_is_stable(20)) {
			success = false;
			break;
		}

		int available = stream->available();
		if (available <= 0) {
			if (!http.connected()) {
				success = false;
				break;
			}
			delay(10);
			continue;
		}

		size_t wanted = manifest->image_size - received;
		if (wanted > sizeof(buffer))
			wanted = sizeof(buffer);
		if (wanted > (size_t)available)
			wanted = (size_t)available;
		size_t count = stream->readBytes(buffer, wanted);
		if (count == 0 || Update.write(buffer, count) != count ||
		    mbedtls_md_update(&hash_context, buffer, count) != 0) {
			success = false;
			break;
		}
		received += count;
	}

	unsigned char actual_digest[32];
	if (success &&
	    (received != manifest->image_size ||
	     mbedtls_md_finish(&hash_context, actual_digest) != 0 ||
	     memcmp(actual_digest, expected_digest, sizeof(actual_digest)) !=
		     0))
		success = false;

	mbedtls_md_free(&hash_context);
	http.end();
	if (!success || !Update.end()) {
		Update.abort();
		return false;
	}
	return true;
}

extern "C" bool ota_update(void)
{
	if (!machine_encoder_is_stable(10000)) {
		platform_log_line("[OTA] Encoder activity detected; update cancelled");
		return false;
	}
	if (!platform_wifi_connect())
		return false;

	WiFiClientSecure client;
	client.setCACert(DROPBOX_OTA_ROOT_CA_PEM);
	client.setTimeout(5000);

	OtaManifest manifest = {};
	if (!fetch_manifest(&client, &manifest)) {
		platform_log_line("[OTA] Manifest download or parsing failed");
		return false;
	}
	if (!version_is_newer(manifest.version,
			      DROPBOX_FIRMWARE_VERSION)) {
		platform_log_line("[OTA] No newer valid firmware version");
		return false;
	}

	unsigned char expected_digest[32];
	unsigned char signature[128];
	size_t signature_length = 0;
	if (!parse_sha256(manifest.sha256, expected_digest) ||
	    mbedtls_base64_decode(signature, sizeof(signature),
				  &signature_length,
				  (const unsigned char *)manifest.signature,
				  strlen(manifest.signature)) != 0 ||
	    !verify_manifest_signature(&manifest, signature,
				       signature_length)) {
		platform_log_line("[OTA] Manifest signature verification failed");
		return false;
	}

	platform_log("[OTA] Installing version %s\n", manifest.version);
	if (!apply_firmware(&client, &manifest, expected_digest)) {
		platform_log_line("[OTA] Image verification or installation failed");
		return false;
	}

	platform_log_line("[OTA] Update verified; rebooting into new image");
	Serial.flush();
	delay(100);
	ESP.restart();
	return true;
}

extern "C" bool ota_confirm_boot(void)
{
	const esp_partition_t *running_partition =
		esp_ota_get_running_partition();
	esp_ota_img_states_t state;
	esp_err_t result =
		esp_ota_get_state_partition(running_partition, &state);
	if (result == ESP_ERR_NOT_FOUND)
		return true;
	if (result != ESP_OK)
		return false;
	if (state != ESP_OTA_IMG_PENDING_VERIFY)
		return true;
	return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
}

#else

extern "C" bool ota_update(void)
{
	platform_log_line("[OTA] Not supported by this board/profile");
	return false;
}

extern "C" bool ota_confirm_boot(void)
{
	return true;
}

#endif
