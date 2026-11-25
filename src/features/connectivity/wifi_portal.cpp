#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../include/features/connectivity/wifi_portal.h"
#include "../../../include/features/display/lcd_driver.h"
#include "../../../include/features/coils/coil_handling.h"
#include "../../../include/features/diagnostics/log_buffer.h"
#include "../../../include/features/diagnostics/log_flash.h"
#if defined(ARDUINO_ARCH_ESP32) && DROPBOX_FEATURE_WIFI && DROPBOX_FEATURE_OTA

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_app_desc.h>
#include <esp_app_format.h>

#include "../../../include/features/connectivity/portal_html.h"
#include "../../../include/features/service/design_source.h"
#include "../../../include/features/storage/design_store.h"
#include "../../../include/features/storage/service_settings.h"
#include "../../../include/dropbox_state.h"
#include "../../../include/firmware_version.h"
#include "../../../include/platform_api.h"

#define WP_HOSTNAME "tilt-loom" // http://tilt-loom.local
#define WP_AP_PASS                                                             \
	"tiltloom" // setup access point password (WPA2 needs 8+ characters)
#define WP_CONNECT_MS 20000 // first connect attempt at boot
#define WP_RETRY_MS                                                            \
	30000 // while not joined: try the saved network again this often
#define WP_CONFIRM_MS                                                          \
	60000 // a new firmware must run this long before it is marked good
#define WP_TASK_STACK 32768

// Setup access point (192.168.4.1) once the board has joined the saved network.
// 1 = keep it running: direct access even when the router works.
// 0 = shut it down while connected (lower radio current); it returns by itself
//     when the connection is lost, so first-time setup still works.
#ifndef DROPBOX_WIFI_AP_STAYS_ON
#define DROPBOX_WIFI_AP_STAYS_ON 0
#endif

namespace
{

WebServer server(80);
DNSServer dns;
String savedSsid, savedPass;
char apSsid[20];
bool apOn = false;
bool captiveOn = false;
volatile uint8_t wifiState = WIFI_STATE_OFF;
volatile int wifiPortalRssi = 0;
portMUX_TYPE firmwareInfoMux = portMUX_INITIALIZER_UNLOCKED;
wifi_portal_firmware_t firmwareInfo = {};

static uint32_t boxColor[4] = {0xE05252, 0xE0A52C, 0x3D7BD6, 0x2FA36B};

static volatile uint8_t lastDisconnectReason = 0;

static bool parse_hex_color(const String &text, uint32_t *out)
{
	if (text.length() != 6)
		return false;
	for (size_t i = 0; i < 6; i++) {
		const char c = text[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
		      (c >= 'A' && c <= 'F')))
			return false;
	}
	*out = (uint32_t)strtoul(text.c_str(), nullptr, 16);
	return true;
}

static void box_colors_load()
{
	Preferences p;
	if (!p.begin("ui", true))
		return;
	const String stored = p.getString("boxcolors", "");
	p.end();
	if (!stored.length())
		return;

	uint32_t parsed[4];
	int pos = 0;
	for (int i = 0; i < 4; i++) {
		int comma = stored.indexOf(',', pos);
		if (comma < 0)
			comma = stored.length();
		String part = stored.substring(pos, comma);
		part.trim();
		if (!parse_hex_color(part, &parsed[i]))
			return;
		pos = comma + 1;
	}
	for (int i = 0; i < 4; i++)
		boxColor[i] = parsed[i];
}

static bool box_colors_save()
{
	char buf[32];
	snprintf(buf, sizeof buf, "%06x,%06x,%06x,%06x", (unsigned)boxColor[0],
		 (unsigned)boxColor[1], (unsigned)boxColor[2],
		 (unsigned)boxColor[3]);

	Preferences p;
	if (!p.begin("ui", false))
		return false;
	const bool ok = p.putString("boxcolors", buf) > 0;
	p.end();
	return ok;
}

static void on_sta_disconnected(arduino_event_id_t, arduino_event_info_t info)
{
	lastDisconnectReason = info.wifi_sta_disconnected.reason;
}

static void running_firmware_build(char *out, size_t capacity)
{
	const esp_app_desc_t *description = esp_app_get_description();
	if (description)
		snprintf(out, capacity, "%s %s", description->date,
			 description->time);
	else
		snprintf(out, capacity, "unknown");
}

extern "C" bool verifyRollbackLater()
{
	return true;
}

static void refresh_firmware_info()
{
	wifi_portal_firmware_t next = {};
	running_firmware_build(next.build, sizeof next.build);
	const esp_partition_t *running = esp_ota_get_running_partition();
	if (running) {
		snprintf(next.slot, sizeof next.slot, "%s", running->label);
		esp_ota_img_states_t state;
		if (esp_ota_get_state_partition(running, &state) == ESP_OK) {
			if (state == ESP_OTA_IMG_PENDING_VERIFY)
				next.state = WIFI_FW_STATE_PENDING;
			else if (state == ESP_OTA_IMG_VALID)
				next.state = WIFI_FW_STATE_CONFIRMED;
		}
	}
	taskENTER_CRITICAL(&firmwareInfoMux);
	firmwareInfo = next;
	taskEXIT_CRITICAL(&firmwareInfoMux);
}

static void confirm_firmware()
{
	const esp_partition_t *running = esp_ota_get_running_partition();
	esp_ota_img_states_t state;
	if (esp_ota_get_state_partition(running, &state) == ESP_OK &&
	    state == ESP_OTA_IMG_PENDING_VERIFY) {
		esp_ota_mark_app_valid_cancel_rollback();
		platform_log("[OTA] new firmware confirmed (slot %s), rollback "
			     "cancelled\n",
			     running->label);
	}
	refresh_firmware_info();
}

static void captive_start()
{
	if (captiveOn)
		return;
	dns.setErrorReplyCode(DNSReplyCode::NoError);
	dns.start(53, "*", WiFi.softAPIP());
	captiveOn = true;
}

static void captive_stop()
{
	if (!captiveOn)
		return;
	dns.stop();
	captiveOn = false;
}

static void ap_start()
{
	if (apOn)
		return;
	WiFi.mode(WIFI_AP_STA);
	WiFi.softAP(apSsid, WP_AP_PASS);
	apOn = true;
	platform_log("[WiFi] AP on: %s  password: %s  http://%s\n", apSsid,
		     WP_AP_PASS, WiFi.softAPIP().toString().c_str());
}

static void ap_stop()
{
	if (!apOn)
		return;
	WiFi.softAPdisconnect(true);
	apOn = false;
}

static String json_escape(const String &s)
{
	String out;
	out.reserve(s.length() + 8);
	for (size_t i = 0; i < s.length(); i++) {
		char c = s[i];
		if (c == '"' || c == '\\') {
			out += '\\';
			out += c;
		} else if ((uint8_t)c < 0x20) {
			char b[8];
			snprintf(b, sizeof b, "\\u%04x", c);
			out += b;
		} else {
			out += c;
		}
	}
	return out;
}

static void handle_scan()
{
	int n = WiFi.scanNetworks();
	String json = "[";
	for (int i = 0; i < n; i++) {
		if (WiFi.SSID(i).length() == 0)
			continue;
		if (json.length() > 1)
			json += ",";
		json += "{\"ssid\":\"" + json_escape(WiFi.SSID(i)) +
			"\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
	}
	json += "]";
	WiFi.scanDelete();
	server.send(200, "application/json", json);
}

static void handle_save()
{
	String ssid = server.arg("ssid");
	String pass = server.arg("password");
	if (ssid.length() < 1 || ssid.length() > 32) {
		server.send(400, "text/plain",
			    "Network name must be 1-32 characters.");
		return;
	}
	if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) {
		server.send(400, "text/plain",
			    "Password must be empty or 8-63 characters.");
		return;
	}

	Preferences p;
	p.begin("wifi", false);
	p.putString("ssid", ssid);
	p.putString("pass", pass);
	p.end();
	platform_log("[WiFi] new network saved: %s, restarting\n",
		     ssid.c_str());

	server.send(200, "text/plain",
		    "Saved. Panel restarts now and joins " + ssid + ".");
	delay(500);
	ESP.restart();
}

static void handle_wifi_reset()
{
	Preferences p;
	p.begin("wifi", false);
	p.remove("ssid");
	p.remove("pass");
	p.end();
	platform_log_line(
	    "[WiFi] saved network cleared, restarting into setup AP");

	server.send(200, "text/plain",
		    "Network forgotten. Restarting into setup mode.");
	delay(500);
	ESP.restart();
}

static void handle_info()
{
	const esp_partition_t *running = esp_ota_get_running_partition();
	char build[sizeof(((wifi_portal_firmware_t *)0)->build)];
	running_firmware_build(build, sizeof build);
	bool sta = WiFi.status() == WL_CONNECTED;
	DesignStoreSpace nvs;
	design_store_space(&nvs);
	const char *state =
	    firmwareInfo.state == WIFI_FW_STATE_PENDING	    ? "pending"
	    : firmwareInfo.state == WIFI_FW_STATE_CONFIRMED ? "confirmed"
							    : "unknown";
	String json = "{";
	json += "\"build\":\"" + json_escape(String(build)) + "\",";
	json += "\"slot\":\"" + String(running ? running->label : "?") + "\",";
	json += "\"state\":\"" + String(state) + "\",";
	json += "\"sta\":" + String(sta ? "true" : "false") + ",";
	json +=
	    "\"ssid\":\"" + json_escape(sta ? WiFi.SSID() : String("")) + "\",";
	json += "\"ip\":\"" + (sta ? WiFi.localIP().toString() : String("")) +
		"\",";
	json += "\"rssi\":" + String(sta ? WiFi.RSSI() : 0) + ",";
	json += "\"ap\":" + String(apOn ? "true" : "false") + ",";
	json += "\"freeHeap\":" + String(ESP.getFreeHeap()) + ",";
	json += "\"freePsram\":" + String(ESP.getFreePsram()) + ",";
	json += "\"nvsUsed\":" + String(nvs.used_bytes) + ",";
	json += "\"nvsTotal\":" + String(nvs.total_bytes) + ",";
	json +=
	    "\"taskStackFree\":" + String(uxTaskGetStackHighWaterMark(NULL));
	json += "}";
	server.send(200, "application/json", json);
}

// Running-state snapshot: mirrors the four LCD status lines.
static void handle_running()
{
	const int idx = current_pick_index;
	const bool idx_valid = total_picks > 0 && idx >= 0 && idx < total_picks;
	uint8_t box = 0, next_box = 0;
	uint16_t set_pos = 0, set_len = 0, next_len = 0;
	if (idx_valid && design_pick_info(idx, &box, &set_pos, &set_len)) {
		const int next_idx = wrap_pick(idx + (set_len - set_pos) + 1);
		design_pick_info(next_idx, &next_box, NULL, &next_len);
	}

	String json = "{";
	json += "\"valid\":true,";
	json += "\"link\":true,";
	json += "\"usb\":false,";
	json +=
	    "\"running\":" + String(loom_running_live() ? "true" : "false") +
	    ",";
	json +=
	    "\"jam\":" + String(machine_state == ST_JAM ? "true" : "false") +
	    ",";
	json += "\"busy\":0,";
	json += "\"test_mode\":0,";
	json += "\"runmode\":1,";
	json += "\"sensors\":0,";
	json += "\"router_rssi\":" + String(wifiPortalRssi) + ",";
	json += "\"mainboard_rssi\":-127,";
	json += "\"poll_ms\":1000,";
	json += "\"box\":" + String(box) + ",";
	json += "\"set_pos\":" + String(set_pos) + ",";
	json += "\"set_len\":" + String(set_len) + ",";
	json += "\"next_box\":" + String(next_box) + ",";
	json += "\"next_len\":" + String(next_len) + ",";
	json += "\"folder\":\"-\",";
	json += "\"col\":[";
	json += "{\"file\":\"-\",\"pick\":" + String(idx + 1) +
		",\"total\":" + String(total_picks) +
		",\"repeat\":" + String(picks_woven) + "}";
	json += "]}";
	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", json);
}

static const char *design_update_label(DesignUpdateState state)
{
	switch (state) {
	case DESIGN_UPDATE_OK:
		return "ok";
	case DESIGN_UPDATE_FLASH_FAILED:
		return "flash_failed";
	case DESIGN_UPDATE_DROPPED:
		return "dropped";
	default:
		return "none";
	}
}

static String design_slot_name(int slot);

static void handle_design_get()
{
	PatternBlock blocks[MAX_BLOCKS];
	const int count = design_snapshot(blocks, MAX_BLOCKS);
	int total = 0;
	for (int i = 0; i < count; i++)
		total += blocks[i].picks;

	const DesignUpdateState state = design_update_state();
	const uint8_t source = service_settings_design_source();

	String json = "{";
	json += "\"count\":" + String(count) + ",";
	json += "\"total\":" + String(total) + ",";
	json += "\"max_blocks\":" + String(MAX_BLOCKS) + ",";
	json += "\"max_picks\":" + String(MAX_PICKS_TOTAL) + ",";
	json += "\"source_id\":" + String(source) + ",";
	json += "\"source_name\":\"" +
		json_escape(design_slot_name(design_source_slot(source))) +
		"\",";
	json += "\"colors\":[";
	for (int i = 0; i < 4; i++) {
		char hex[8];
		snprintf(hex, sizeof hex, "#%06x", (unsigned)boxColor[i]);
		if (i)
			json += ",";
		json += "\"" + String(hex) + "\"";
	}
	json += "],";
	json +=
	    "\"last\":{\"state\":\"" + String(design_update_label(state)) +
	    "\",\"age_ms\":" +
	    String(state == DESIGN_UPDATE_NONE ? 0 : design_update_age_ms()) +
	    "},";
	json += "\"pending\":" +
		String(design_update_pending() ? "true" : "false") + ",";
	json += "\"blocks\":[";
	for (int i = 0; i < count; i++) {
		if (i)
			json += ",";
		json += "{\"box\":" + String(blocks[i].box) +
			",\"picks\":" + String(blocks[i].picks) + "}";
	}
	json += "]}";

	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", json);
}

static void send_design_error(int code, const char *error)
{
	server.sendHeader("Cache-Control", "no-store");
	server.send(code, "application/json",
		    String("{\"ok\":false,\"error\":\"") + error + "\"}");
}

static void send_design_limit_error()
{
	char msg[80];
	snprintf(msg, sizeof(msg),
		 "box 1-4, picks 1-%d, max %d blocks / %d picks",
		 MAX_PICKS_PER_BLOCK, MAX_BLOCKS, MAX_PICKS_TOTAL);
	send_design_error(400, msg);
}

static void handle_design_colors()
{
	if (!server.hasArg("colors")) {
		send_design_error(400, "missing colors");
		return;
	}

	const String body = server.arg("colors");
	uint32_t parsed[4];
	int count = 0;
	int pos = 0;

	while (pos < (int)body.length() && count < 4) {
		int comma = body.indexOf(',', pos);
		if (comma < 0)
			comma = body.length();
		String part = body.substring(pos, comma);
		part.trim();
		if (!parse_hex_color(part, &parsed[count])) {
			send_design_error(400,
					  "colors must be four rrggbb values");
			return;
		}
		count++;
		pos = comma + 1;
	}

	if (count != 4) {
		send_design_error(400, "need four colors");
		return;
	}

	uint32_t previous[4];
	for (int i = 0; i < 4; i++) {
		previous[i] = boxColor[i];
		boxColor[i] = parsed[i];
	}

	if (!box_colors_save()) {
		for (int i = 0; i < 4; i++)
			boxColor[i] = previous[i];
		send_design_error(500, "could not save colors");
		return;
	}

	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", "{\"ok\":true}");
}

/* ---- Saved designs (NVS slots 0..15; source ids 0..16) ---- */

static String design_slot_name(int slot)
{
	if (slot < 0)
		return "Factory";
	if (slot == DESIGN_STORE_ACTIVE_SLOT)
		return "Stored";

	DesignStoreInfo info;
	if (!design_store_info((uint8_t)slot, &info) || !info.name[0]) {
		char fallback[16];
		snprintf(fallback, sizeof fallback, "Design %d", slot);
		return String(fallback);
	}
	return String(info.name);
}

static void append_design_json(String &json, int slot, bool first)
{
	DesignStoreInfo info;
	const bool stored =
	    slot >= 0 && design_store_info((uint8_t)slot, &info);

	String name;
	if (slot < 0) {
		name = "Factory";
	} else if (slot == DESIGN_STORE_ACTIVE_SLOT) {
		name = "Stored";
	} else if (stored && info.name[0]) {
		name = info.name;
	} else {
		char fallback[16];
		snprintf(fallback, sizeof fallback, "Design %d", slot);
		name = fallback;
	}

	const uint8_t source =
	    slot < 0 ? DESIGN_SOURCE_FACTORY
		     : (uint8_t)(slot == DESIGN_STORE_ACTIVE_SLOT
				     ? DESIGN_SOURCE_USER
				     : DESIGN_SOURCE_SLOT_FIRST + slot - 1);

	if (!first)
		json += ",";
	json += "{\"slot\":" + String(slot) + ",";
	json += "\"source\":" + String(source) + ",";
	json += "\"name\":\"" + json_escape(name) + "\",";
	json += "\"blocks\":" + String(stored ? info.blocks : 0) + ",";
	json += "\"picks\":" + String(stored ? info.picks : 0) + ",";
	json += "\"stored\":" + String(stored ? "true" : "false") + ",";
	json += "\"active\":" +
		String(service_settings_design_source() == source ? "true"
								  : "false") +
		"}";
}

static void handle_designs_get()
{
	DesignStoreSpace space;
	design_store_space(&space);

	String json = "{";
	json += "\"available\":" + String(space.available_entries) + ",";
	json += "\"reserve\":" + String(DESIGN_STORE_RESERVE_ENTRIES) + ",";
	json += "\"used\":" + String(space.used_bytes) + ",";
	json += "\"total\":" + String(space.total_bytes) + ",";
	json += "\"slots\":" + String(DESIGN_STORE_SLOTS) + ",";
	json += "\"next_slot\":" + String(design_store_free_slot()) + ",";
	json += "\"designs\":[";
	append_design_json(json, -1, true);
	append_design_json(json, DESIGN_STORE_ACTIVE_SLOT, false);
	for (uint8_t slot = DESIGN_STORE_ACTIVE_SLOT + 1;
	     slot < DESIGN_STORE_SLOTS; slot++) {
		if (design_store_exists(slot))
			append_design_json(json, slot, false);
	}
	json += "]}";

	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", json);
}

static bool read_slot_arg(int *slot, int minimum)
{
	if (!server.hasArg("slot"))
		return false;
	const String text = server.arg("slot");
	char *end = nullptr;
	const long value = strtol(text.c_str(), &end, 10);
	if (end == text.c_str() || *end != '\0' || value < minimum ||
	    value >= DESIGN_STORE_SLOTS)
		return false;
	*slot = (int)value;
	return true;
}

static void handle_designs_add()
{
	if (!design_store_available()) {
		send_design_error(409, "this board has no design store");
		return;
	}

	String name = server.arg("name");
	name.trim();
	if (!name.length() || !design_record_name_valid(name.c_str())) {
		char msg[48];
		snprintf(msg, sizeof msg,
			 "name must be 1-%d printable characters",
			 DESIGN_RECORD_NAME_MAX);
		send_design_error(400, msg);
		return;
	}

	const int slot = design_store_free_slot();
	if (slot < 0) {
		send_design_error(409, "all design slots are used");
		return;
	}

	PatternBlock blocks[MAX_BLOCKS];
	const int count = design_snapshot(blocks, MAX_BLOCKS);
	if (count < 1) {
		send_design_error(409, "the running design is empty");
		return;
	}

	if (!design_store_add((uint8_t)slot, name.c_str(), blocks, count)) {
		send_design_error(409, "storage is full");
		return;
	}
	platform_log("[DESIGN] slot %d saved as %s (%d blocks)\n", slot,
		     name.c_str(), count);

	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json",
		    "{\"ok\":true,\"slot\":" + String(slot) + "}");
}

static void handle_designs_rename()
{
	int slot = 0;
	if (!read_slot_arg(&slot, DESIGN_STORE_ACTIVE_SLOT)) {
		send_design_error(400, "bad slot");
		return;
	}

	const String name = server.arg("name");
	if (!name.length() || !design_record_name_valid(name.c_str())) {
		char msg[48];
		snprintf(msg, sizeof msg,
			 "name must be 1-%d printable characters",
			 DESIGN_RECORD_NAME_MAX);
		send_design_error(400, msg);
		return;
	}

	if (slot == DESIGN_STORE_ACTIVE_SLOT) {
		send_design_error(409,
				  "the Stored design keeps its fixed name");
		return;
	}

	if (!design_store_rename((uint8_t)slot, name.c_str())) {
		send_design_error(409,
				  "rename failed: slot empty or storage full");
		return;
	}

	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", "{\"ok\":true}");
}

static void handle_designs_delete()
{
	int slot = 0;
	if (!read_slot_arg(&slot, DESIGN_STORE_ACTIVE_SLOT + 1)) {
		send_design_error(400, "bad slot");
		return;
	}

	if (design_source_slot(service_settings_design_source()) == slot) {
		send_design_error(409,
				  "this design is running; switch away first");
		return;
	}

	if (!design_store_erase((uint8_t)slot)) {
		send_design_error(409, "delete failed");
		return;
	}
	platform_log("[DESIGN] slot %d deleted\n", slot);

	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", "{\"ok\":true}");
}

static void handle_designs_download()
{
	int slot = DESIGN_STORE_ACTIVE_SLOT;
	if (server.hasArg("slot") &&
	    !read_slot_arg(&slot, DESIGN_STORE_ACTIVE_SLOT)) {
		send_design_error(400, "bad slot");
		return;
	}

	PatternBlock blocks[MAX_BLOCKS];
	int count = 0;
	if (!design_store_read((uint8_t)slot, blocks, MAX_BLOCKS, &count)) {
		send_design_error(404, "no design in that slot");
		return;
	}

	String csv;
	csv.reserve((size_t)count * 8 + 1);
	for (int i = 0; i < count; i++) {
		csv += String(blocks[i].box) + "," + String(blocks[i].picks) +
		       "\n";
	}

	char safe[DESIGN_RECORD_NAME_MAX + 8];
	const String name = design_slot_name(slot);
	size_t used = 0;
	for (size_t i = 0; i < name.length() && used < DESIGN_RECORD_NAME_MAX;
	     i++) {
		const char c = name.charAt(i);
		const bool keep =
		    (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		    (c >= '0' && c <= '9') || c == '-' || c == '_';
		safe[used++] = keep ? c : '_';
	}
	safe[used] = '\0';
	if (!used)
		snprintf(safe, sizeof safe, "design-%d", slot);
	strncat(safe, ".csv", sizeof safe - strlen(safe) - 1);

	server.sendHeader("Cache-Control", "no-store");
	server.sendHeader("Content-Disposition",
			  String("attachment; filename=\"") + safe + "\"");
	server.send(200, "text/csv", csv);
}

/* The machine loop applies the switch on its next pass, so the running
 * pattern is never replaced underneath the pick logic. */
static void handle_design_source()
{
	const String wanted = server.arg("source");
	uint8_t source;
	if (wanted.equalsIgnoreCase("factory")) {
		source = DESIGN_SOURCE_FACTORY;
	} else if (wanted.equalsIgnoreCase("user")) {
		source = DESIGN_SOURCE_USER;
	} else {
		char *end = nullptr;
		const long value = strtol(wanted.c_str(), &end, 10);
		if (end == wanted.c_str() || *end != '\0' || value < 0 ||
		    value > DESIGN_SOURCE_MAX) {
			send_design_error(
			    400, "source must be user, factory or a design id");
			return;
		}
		source = (uint8_t)value;
	}

	if (service_settings_design_source() == source) {
		server.sendHeader("Cache-Control", "no-store");
		server.send(200, "application/json",
			    "{\"ok\":true,\"queued\":false}");
		return;
	}

	switch (design_request_source(source)) {
	case DESIGN_REQUEST_OK:
		server.sendHeader("Cache-Control", "no-store");
		server.send(200, "application/json",
			    "{\"ok\":true,\"queued\":true}");
		return;
	case DESIGN_REQUEST_INVALID:
		send_design_error(400, "bad source");
		return;
	default:
		send_design_error(409, "machine still moving (wait 2 s after "
				       "it stops) or a save is already queued");
		return;
	}
}

static void handle_design_post()
{
	if (!server.hasArg("blocks")) {
		send_design_error(400, "missing blocks");
		return;
	}

	const String body = server.arg("blocks");
	PatternBlock blocks[MAX_BLOCKS];
	int count = 0;
	int pos = 0;

	while (pos < (int)body.length()) {
		int nl = body.indexOf('\n', pos);
		if (nl < 0)
			nl = body.length();

		String line = body.substring(pos, nl);
		pos = nl + 1;
		line.trim();
		if (!line.length())
			continue;

		if (count >= MAX_BLOCKS) {
			send_design_error(400, "too many blocks");
			return;
		}

		const char *text = line.c_str();
		char *end = nullptr;
		const long box = strtol(text, &end, 10);
		if (end == text || *end != ',') {
			send_design_error(400, "each line must be box,picks");
			return;
		}
		const char *picks_text = end + 1;
		const long picks = strtol(picks_text, &end, 10);
		if (end == picks_text || *end != '\0') {
			send_design_error(400, "each line must be box,picks");
			return;
		}

		if (box < 1 || box > 4 || picks < 1 ||
		    picks > MAX_PICKS_PER_BLOCK) {
			send_design_limit_error();
			return;
		}

		blocks[count].box = (uint8_t)box;
		blocks[count].picks = (uint16_t)picks;
		count++;
	}

	if (count == 0) {
		send_design_error(400, "design is empty");
		return;
	}

	switch (design_request_update(blocks, count)) {
	case DESIGN_REQUEST_OK:
		server.sendHeader("Cache-Control", "no-store");
		server.send(200, "application/json", "{\"ok\":true}");
		return;
	case DESIGN_REQUEST_INVALID:
		send_design_limit_error();
		return;
	default:
		send_design_error(409, "machine still moving (wait 2 s after "
				       "it stops) or a save is already queued");
		return;
	}
}

static void handle_link()
{
	String json = "{";
	json += "\"mode\":0,";
	json += "\"active\":\"Wi-Fi\",";
	json += "\"linked\":true,";
	json += "\"main_board_joined\":false,";
	json += "\"mainboard_rssi\":-127,";
	json += "\"tx\":0,";
	json += "\"rx\":0,";
	json += "\"poll_ok\":0,";
	json += "\"poll_fail\":0,";
	json += "\"reconnects\":0,";
	json += "\"rtt_avg_ms\":0,";
	json += "\"rtt_max_ms\":0,";
	json += "\"frames\":[]";
	json += "}";
	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", json);
}

static const struct {
	const char *name;
	uint8_t code;
} command_names[] = {
    {"jog_fwd", PANEL_CMD_JOG_FWD},	  {"jog_back", PANEL_CMD_JOG_BACK},
    {"block_next", PANEL_CMD_BLOCK_NEXT}, {"block_prev", PANEL_CMD_BLOCK_PREV},
    {"pick_first", PANEL_CMD_PICK_FIRST}, {"pick_at", PANEL_CMD_PICK_AT},
};

static uint8_t command_code(const String &name)
{
	for (size_t i = 0; i < sizeof command_names / sizeof command_names[0];
	     i++) {
		if (name == command_names[i].name)
			return command_names[i].code;
	}
	return 0;
}

static const char *command_label(uint8_t code)
{
	for (size_t i = 0; i < sizeof command_names / sizeof command_names[0];
	     i++) {
		if (code == command_names[i].code)
			return command_names[i].name;
	}
	return NULL;
}

static volatile uint8_t lastCommand;
static volatile uint32_t lastCommandMs;

static void handle_command()
{
	const uint8_t code = command_code(server.arg("cmd"));
	if (code == 0) {
		server.send(400, "application/json",
			    "{\"error\":\"unknown cmd\"}");
		return;
	}
	if (ota_upload_active()) {
		/* The panel keypad is ignored during an update too. */
		server.send(409, "application/json",
			    "{\"error\":\"firmware update in progress\"}");
		return;
	}
	if (machine_state != ST_RUN) {
		server.send(
		    409, "application/json",
		    "{\"error\":\"panel is not on the running screen\"}");
		return;
	}
	if (total_picks <= 0) {
		server.send(409, "application/json",
			    "{\"error\":\"no design loaded\"}");
		return;
	}
	uint32_t pick = 0;
	if (code == PANEL_CMD_PICK_AT) {
		const long wanted = server.arg("pick").toInt();
		if (wanted < 1 || wanted > total_picks) {
			server.send(400, "application/json",
				    "{\"error\":\"pick must be 1-" +
					String(total_picks) + "\"}");
			return;
		}
		pick = (uint32_t)wanted;
	}
	if (!panel_command_post(code, pick)) {
		server.send(429, "application/json",
			    "{\"error\":\"too many commands, retry\"}");
		return;
	}
	lastCommand = code;
	lastCommandMs = millis();
	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", "{\"ok\":true}");
}

static void handle_command_status()
{
	const char *label = command_label(lastCommand);
	String json = "{";
	json += "\"last\":";
	if (label != NULL) {
		json += "\"";
		json += label;
		json += "\"";
	} else {
		json += "null";
	}
	json +=
	    ",\"age_ms\":" +
	    String(label != NULL ? (uint32_t)(millis() - lastCommandMs) : 0);
	json += ",\"state\":\"";
	json += machine_state == ST_RUN ? "run" : "jam";
	json += "\"}";
	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", json);
}

static void handle_menu()
{
	server.sendHeader("Cache-Control", "no-store");
	server.send(200, "application/json", "{\"valid\":false}");
}

static void handle_not_found()
{
	if (captiveOn) {
		server.sendHeader("Location",
				  "http://" + WiFi.softAPIP().toString() + "/");
		server.send(302, "text/plain", "");
	} else {
		server.send(404, "text/plain", "Not found");
	}
}

static bool otaStarted = false;
static bool otaFailed = false;
static bool otaDone = false;
static String otaError;
static volatile bool otaUploading = false;
static volatile uint32_t otaLastChunkMs = 0;

static void ota_fail(const String &why)
{
	if (otaStarted)
		Update.abort();
	otaStarted = false;
	otaUploading = false;
	otaFailed = true;
	otaError = why;
	platform_log("[OTA] FAILED: %s\n", why.c_str());
}

static bool ota_header_ok(const uint8_t *buf, size_t len)
{
	if (len < sizeof(esp_image_header_t) ||
	    buf[0] != ESP_IMAGE_HEADER_MAGIC) {
		ota_fail("not an ESP32 firmware file");
		return false;
	}
	const esp_image_header_t *h = (const esp_image_header_t *)buf;
	if (h->chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID) {
		ota_fail("wrong board image (chip id " + String(h->chip_id) +
			 ", this device needs " +
			 String(CONFIG_IDF_FIRMWARE_CHIP_ID) + ")");
		return false;
	}
	return true;
}

static void handle_upload_chunk()
{
	HTTPUpload &up = server.upload();
	switch (up.status) {
	case UPLOAD_FILE_START:
		otaStarted = otaFailed = otaDone = false;
		otaError = "";
		otaUploading = true;
		otaLastChunkMs = millis();
		platform_log("[OTA] upload started: %s\n", up.filename.c_str());
		break;

	case UPLOAD_FILE_WRITE:
		if (otaFailed)
			return;
		otaLastChunkMs = millis();
		if (!otaStarted) {
			if (!ota_header_ok(up.buf, up.currentSize))
				return;
			if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
				ota_fail(Update.errorString());
				return;
			}
			otaStarted = true;
		}
		if (Update.write(up.buf, up.currentSize) != up.currentSize)
			ota_fail(Update.errorString());
		break;

	case UPLOAD_FILE_END:
		if (otaFailed)
			return;
		if (!otaStarted) {
			ota_fail("empty file");
			return;
		}
		if (Update.end(true)) {
			otaDone = true;
			otaStarted = false;
			platform_log("[OTA] %u bytes written and verified\n",
				     (unsigned)up.totalSize);
		} else {
			ota_fail(Update.errorString());
		}
		otaUploading = false;
		break;

	case UPLOAD_FILE_ABORTED:
		ota_fail("upload aborted");
		break;
	}
}

static void handle_upload_done()
{
	server.sendHeader("Connection", "close");
	if (otaDone && !otaFailed) {
		server.send(200, "text/plain", "OK");
		platform_log_line("[OTA] restarting into the new firmware");
		Serial.flush();
		coil_release_active();
		for (int n = 3; n > 0; n--) {
			char line[LCD_COLS + 1];
			lcd_print_line(0, "Image written OK");
			snprintf(line, sizeof line, "Restarting in %d...", n);
			lcd_print_line(1, line);
			lcd_print_line(2, "Do not power off");
			lcd_print_line(3, "");
			delay(1000);
		}
		ESP.restart();
	} else {
		server.send(500, "text/plain",
			    otaError.length() ? otaError
					      : String("no firmware received"));
	}
}

static void handle_panel_logs()
{
	server.sendHeader("Cache-Control", "no-store");
	const bool have_ram = log_buffer_ready();
	const bool have_flash = flash_log_ready();
	if (!have_ram && !have_flash) {
		server.send(200, "text/plain; charset=utf-8",
			    "No panel log ring in this build.");
		return;
	}

	uint32_t first = have_flash ? flash_log_first_seq() : 0;
	if (first == 0 && have_ram)
		first = log_buffer_first_seq();

	uint32_t since = first;
	if (server.hasArg("since"))
		since =
		    (uint32_t)strtoul(server.arg("since").c_str(), nullptr, 10);
	if (first != 0 && since < first)
		since = first;

	const size_t chunk = 4096;
	char *buf = (char *)malloc(chunk);
	if (buf == nullptr) {
		server.send(503, "text/plain", "log buffer busy");
		return;
	}

	const uint32_t end =
	    have_ram ? log_buffer_next_seq() : flash_log_last_seq() + 1;
	server.sendHeader("X-Log-Next", String(end));
	server.setContentLength(CONTENT_LENGTH_UNKNOWN);
	server.send(200, "text/plain; charset=utf-8", "");

	/* Stored history first, then the lines still only in the RAM ring. */
	if (have_flash) {
		for (;;) {
			uint32_t next = since;
			const size_t n =
			    flash_log_read(since, buf, chunk, &next);
			if (n == 0 || next == since ||
			    !server.client().connected())
				break;
			server.sendContent(buf, n);
			since = next;
			delay(1);
		}
	}

	if (have_ram) {
		for (;;) {
			uint32_t read_next = since;
			const size_t n =
			    log_buffer_read(since, buf, chunk, &read_next);
			if (n == 0 || read_next == since ||
			    !server.client().connected())
				break;
			server.sendContent(buf, n);
			since = read_next;
			delay(1); // feed the core-0 idle task while streaming
		}
	}
	server.sendContent("");
	free(buf);
}

static void handle_logs_download()
{
	server.sendHeader("Cache-Control", "no-store");
	if (!flash_log_ready()) {
		server.send(200, "text/plain; charset=utf-8",
			    "No flash log in this build.");
		return;
	}

	const size_t chunk = 4096;
	char *buf = (char *)malloc(chunk);
	if (buf == nullptr) {
		server.send(503, "text/plain", "log buffer busy");
		return;
	}

	server.sendHeader("Content-Disposition",
			  "attachment; filename=panel-log.txt");
	server.setContentLength(CONTENT_LENGTH_UNKNOWN);
	server.send(200, "text/plain; charset=utf-8", "");

	uint32_t since = flash_log_first_seq();
	while (server.client().connected()) {
		uint32_t next = since;
		const size_t n = flash_log_read(since, buf, chunk, &next);
		if (n == 0 || next == since)
			break;
		server.sendContent(buf, n);
		since = next;
		delay(1);
	}
	server.sendContent("");
	free(buf);
}

} // namespace

static void portal_task(void *)
{
	platform_log("[WiFi] heap free: %u, psram free: %u (task start)\n",
		     (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
	refresh_firmware_info();
	Preferences p;
	p.begin("wifi", true);
	savedSsid = p.getString("ssid", "");
	savedPass = p.getString("pass", "");
	p.end();
	box_colors_load();

	uint64_t mac = ESP.getEfuseMac();
	snprintf(apSsid, sizeof apSsid, "TilT-Loom-%02X%02X",
		 (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));

	WiFi.persistent(false);
	WiFi.setHostname(WP_HOSTNAME);
	WiFi.mode(WIFI_STA);
	WiFi.setSleep(false);
	WiFi.setAutoReconnect(false);
	WiFi.onEvent(on_sta_disconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

	WiFi.setTxPower(WIFI_POWER_8_5dBm);
	ap_start();
	platform_log("[WiFi] heap free: %u, psram free: %u (after AP start)\n",
		     (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
	if (savedSsid.length()) {
		platform_log("[WiFi] connecting to %s (DHCP)...\n",
			     savedSsid.c_str());
		WiFi.begin(savedSsid.c_str(), savedPass.c_str());
		uint32_t t0 = millis();
		while (WiFi.status() != WL_CONNECTED &&
		       millis() - t0 < WP_CONNECT_MS)
			vTaskDelay(pdMS_TO_TICKS(100));
		if (WiFi.status() != WL_CONNECTED) {
			platform_log("[WiFi] could not join %s (reason %u)\n",
				     savedSsid.c_str(), lastDisconnectReason);
			captive_start();
		}
	} else {
		platform_log_line("[WiFi] no saved network");
		captive_start();
	}
	platform_log("[WiFi] heap free: %u, psram free: %u (after captive)\n",
		     (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());

	// mDNS disabled: the ESP-IDF mDNS task busy-loops on CPU0 (priority 1)
	// and starves the idle task, tripping the 5s task watchdog. Use the AP
	// IP instead.
	platform_log("[WiFi] heap free: %u, psram free: %u (after MDNS)\n",
		     (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());

	/* send_P streams the page from flash. send(..., PORTAL_HTML) would copy
	 * the whole 40 KB into one heap String, which this board cannot always
	 * allocate, and the client then gets an empty page. */
	server.on("/", HTTP_GET,
		  []() { server.send_P(200, "text/html", PORTAL_HTML); });
	server.on("/scan", HTTP_GET, handle_scan);
	server.on("/save", HTTP_POST, handle_save);
	server.on("/wifi/reset", HTTP_POST, handle_wifi_reset);
	server.on("/info", HTTP_GET, handle_info);
	server.on("/running", HTTP_GET, handle_running);
	server.on("/design", HTTP_GET, handle_design_get);
	server.on("/design", HTTP_POST, handle_design_post);
	server.on("/design/source", HTTP_POST, handle_design_source);
	server.on("/design/colors", HTTP_POST, handle_design_colors);
	server.on("/designs", HTTP_GET, handle_designs_get);
	server.on("/designs/add", HTTP_POST, handle_designs_add);
	server.on("/designs/rename", HTTP_POST, handle_designs_rename);
	server.on("/designs/delete", HTTP_POST, handle_designs_delete);
	server.on("/designs/download", HTTP_GET, handle_designs_download);
	server.on("/link", HTTP_GET, handle_link);
	server.on("/menu", HTTP_GET, handle_menu);
	server.on("/command", HTTP_POST, handle_command);
	server.on("/command", HTTP_GET, handle_command_status);
	server.on("/logs", HTTP_GET, handle_panel_logs);
	server.on("/logs/download", HTTP_GET, handle_logs_download);
	server.on("/update", HTTP_POST, handle_upload_done,
		  handle_upload_chunk);
	server.onNotFound(handle_not_found);
	yield();
	vTaskDelay(pdMS_TO_TICKS(500));
	server.begin();
	platform_log(
	    "[WiFi] heap free: %u, psram free: %u (after server.begin)\n",
	    (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());

	bool wasConnected = false, confirmed = false;
	uint32_t lastRetry = millis(), lastCheck = 0;

	for (;;) {
		if (captiveOn)
			dns.processNextRequest();
		server.handleClient();

		uint32_t now = millis();
		if (now - lastCheck >= 1000) {
			lastCheck = now;
			bool connected = WiFi.status() == WL_CONNECTED;
			if (connected && !wasConnected) {
				char build[sizeof(
				    ((wifi_portal_firmware_t *)0)->build)];
				running_firmware_build(build, sizeof build);
				platform_log("[WiFi] connected to %s, IP %s, "
					     "http://%s.local\n",
					     WiFi.SSID().c_str(),
					     WiFi.localIP().toString().c_str(),
					     WP_HOSTNAME);
				platform_log(
				    "[WiFi] firmware build %s, slot %s, signal "
				    "%d dBm\n",
				    build,
				    esp_ota_get_running_partition()->label,
				    WiFi.RSSI());
#if DROPBOX_WIFI_AP_STAYS_ON
				platform_log_line(
				    "[WiFi] AP stays on, setup redirect off");
#else
				ap_stop();
				platform_log_line(
				    "[WiFi] AP off while connected, setup "
				    "redirect off");
#endif
				captive_stop();
			} else if (!connected && wasConnected) {
				platform_log_line(
				    "[WiFi] connection lost, reconnecting...");
				ap_start();
				captive_start();
			}
			if (!connected) {
				if (savedSsid.length() &&
				    now - lastRetry >= WP_RETRY_MS) {
					lastRetry = now;
					platform_log("[WiFi] retry %s (last "
						     "reason %u)\n",
						     savedSsid.c_str(),
						     lastDisconnectReason);
					WiFi.disconnect();
					WiFi.begin(savedSsid.c_str(),
						   savedPass.c_str());
				}
			}
			wasConnected = connected;
			wifiPortalRssi = connected ? WiFi.RSSI() : 0;
			wifiState = connected ? WIFI_STATE_CONNECTED
				    : apOn    ? WIFI_STATE_SETUP_AP
					      : WIFI_STATE_OFF;

			if (!confirmed && now >= WP_CONFIRM_MS) {
				confirm_firmware();
				confirmed = true;
			}
		}
		vTaskDelay(pdMS_TO_TICKS(2));
	}
}

uint8_t wifi_portal_state(void)
{
	return wifiState;
}

int wifi_portal_rssi(void)
{
	return wifiPortalRssi;
}

void wifi_portal_firmware_snapshot(wifi_portal_firmware_t *out)
{
	taskENTER_CRITICAL(&firmwareInfoMux);
	*out = firmwareInfo;
	taskEXIT_CRITICAL(&firmwareInfoMux);
}

bool ota_upload_active(void)
{
	return otaUploading && (uint32_t)(millis() - otaLastChunkMs) < 10000;
}

bool wifi_portal_start(void)
{
	static bool started = false;
	if (started)
		return true;
	BaseType_t r = xTaskCreatePinnedToCore(
	    portal_task, "wifi_portal", WP_TASK_STACK, nullptr, 1, nullptr, 0);
	if (r != pdPASS)
		return false;
	started = true;
	return true;
}

#else

bool wifi_portal_start(void)
{
	return false;
}

uint8_t wifi_portal_state(void)
{
	return WIFI_STATE_OFF;
}

int wifi_portal_rssi(void)
{
	return 0;
}

void wifi_portal_firmware_snapshot(wifi_portal_firmware_t *out)
{
	if (out)
		memset(out, 0, sizeof(*out));
}

bool ota_upload_active(void)
{
	return false;
}

#endif
