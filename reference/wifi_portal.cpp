// Wi-Fi setup + firmware update (OTA) web portal. See wifi_portal.h.
// Everything here runs in one task (portal_task): only that task touches WiFi, WebServer, DNS and
// Update, so none of it needs a lock. It never uses Serial2 / Modbus.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_app_desc.h>
#include <esp_app_format.h>
#include <stdlib.h>
#include "wifi_portal.h"
#include "portal_html.h"
#include "machine.h"                             // machine_web_snapshot(): Running page data for /running
#include "mb_link.h"                             // link monitor for /link
#include "mb_log_buffer.h"                       // panel log ring for /logs

#if defined(__has_include)
#if __has_include("firmware_build_stamp.h")
#include "firmware_build_stamp.h"
#endif
#endif

#define WP_HOSTNAME        "tilt-loom"   // http://tilt-loom.local
#define WP_AP_PASS         "tiltloom"    // setup access point password (WPA2 needs 8+ characters)
#define WP_CONNECT_MS      20000         // first connect attempt at boot
#define WP_RETRY_MS        30000         // while not joined: try the saved network again this often
#define WP_CONFIRM_MS      60000         // a new firmware must run this long before it is marked good
#define WP_TASK_STACK      8192

static WebServer server(80);
static DNSServer dns;
static String savedSsid, savedPass;
static char apSsid[20];
static bool apOn = false;
static bool captiveOn = false;   // DNS + redirect to the setup page: only while NOT joined to the router
static volatile uint8_t wifiState = WIFI_STATE_OFF;   // written here only, read by the Running page
static volatile int wifiPortalRssi = 0;                // signed dBm from the panel's Wi-Fi connection to the router
static portMUX_TYPE firmwareInfoMux = portMUX_INITIALIZER_UNLOCKED;
static wifi_portal_firmware_t firmwareInfo = {};

// Why the last join failed. Written by the Wi-Fi event task, only read (printed) by portal_task.
// Common codes: 15 = wrong password (4-way handshake timeout), 201 = network not found,
// 202 = auth failed, 2 = auth expired, 8 = we disconnected ourselves.
static volatile uint8_t lastDisconnectReason = 0;

static void on_sta_disconnected(arduino_event_id_t, arduino_event_info_t info)
{
  lastDisconnectReason = info.wifi_sta_disconnected.reason;
}

static void running_firmware_build(char *out, size_t capacity)
{
#ifdef PANEL_BUILD_STAMP
  snprintf(out, capacity, "%s", PANEL_BUILD_STAMP);
#else
  const esp_app_desc_t *description = esp_app_get_description();
  if (description)
    snprintf(out, capacity, "%s %s", description->date, description->time);
  else
    snprintf(out, capacity, "unknown");
#endif
}

// ---- rollback ----
// The Arduino core normally marks a new OTA image "valid" at the very start of boot. Returning true
// here tells it "not yet": the image stays PENDING_VERIFY until confirm_firmware() below. If the new
// firmware crashes or resets before that, the bootloader starts the previous one again.
// extern "C": the core declares this weak function in a .c file, so the names must match C linkage.
extern "C" bool verifyRollbackLater() { return true; }

static void refresh_firmware_info()
{
  wifi_portal_firmware_t next = {};
  running_firmware_build(next.build, sizeof next.build);
  const esp_partition_t *running = esp_ota_get_running_partition();
  if (running) {
    snprintf(next.slot, sizeof next.slot, "%s", running->label);
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) == ESP_OK) {
      if (state == ESP_OTA_IMG_PENDING_VERIFY) next.state = WIFI_FW_STATE_PENDING;
      else if (state == ESP_OTA_IMG_VALID) next.state = WIFI_FW_STATE_CONFIRMED;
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
  if (esp_ota_get_state_partition(running, &state) == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.printf("[OTA] new firmware confirmed (slot %s), rollback cancelled\n", running->label);
  }
  refresh_firmware_info();
}

// ---- access point ----
// Once on, the AP stays on: the main board joins it for the Wi-Fi Modbus link (PLAN.txt).
// Only the captive setup page is switched off while the panel is joined to the router.
static void captive_start()
{
  if (captiveOn) return;
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());            // every name -> the panel: phones open the setup page
  captiveOn = true;
}

static void captive_stop()
{
  if (!captiveOn) return;
  dns.stop();
  captiveOn = false;
}

static void ap_start()
{
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSsid, WP_AP_PASS);
  apOn = true;
  Serial.printf("[WiFi] AP on: %s  password: %s  http://%s\n", apSsid, WP_AP_PASS, WiFi.softAPIP().toString().c_str());
}

// ---- web handlers ----
static String json_escape(const String &s)
{
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
    else out += c;
  }
  return out;
}

static void handle_scan()
{
  int n = WiFi.scanNetworks();                    // blocks ~2-4 s, only this task waits
  String json = "[";
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i).length() == 0) continue;     // hidden networks
    if (json.length() > 1) json += ",";
    json += "{\"ssid\":\"" + json_escape(WiFi.SSID(i)) + "\",\"rssi\":" + String(WiFi.RSSI(i)) + "}";
  }
  json += "]";
  WiFi.scanDelete();
  server.send(200, "application/json", json);
}

static void handle_save()
{
  String ssid = server.arg("ssid");
  String pass = server.arg("password");
  if (ssid.length() < 1 || ssid.length() > 32) { server.send(400, "text/plain", "Network name must be 1-32 characters."); return; }
  if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) { server.send(400, "text/plain", "Password must be empty or 8-63 characters."); return; }

  Preferences p;
  p.begin("wifi", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
  Serial.printf("[WiFi] new network saved: %s, restarting\n", ssid.c_str());

  server.send(200, "text/plain", "Saved. Panel restarts now and joins " + ssid + ".");
  delay(500);                                     // let the reply leave before the restart
  ESP.restart();
}

static void handle_info()
{
  const esp_partition_t *running = esp_ota_get_running_partition();
  char build[sizeof(((wifi_portal_firmware_t *)0)->build)];
  running_firmware_build(build, sizeof build);
  bool sta = WiFi.status() == WL_CONNECTED;
  const char *state = firmwareInfo.state == WIFI_FW_STATE_PENDING ? "pending" :
                      firmwareInfo.state == WIFI_FW_STATE_CONFIRMED ? "confirmed" : "unknown";
  String json = "{";
  json += "\"build\":\"" + json_escape(String(build)) + "\",";
  json += "\"slot\":\"" + String(running ? running->label : "?") + "\",";
  json += "\"state\":\"" + String(state) + "\",";
  json += "\"sta\":" + String(sta ? "true" : "false") + ",";
  json += "\"ssid\":\"" + json_escape(sta ? WiFi.SSID() : String("")) + "\",";
  json += "\"ip\":\"" + (sta ? WiFi.localIP().toString() : String("")) + "\",";
  json += "\"rssi\":" + String(sta ? WiFi.RSSI() : 0) + ",";
  json += "\"ap\":" + String(apOn ? "true" : "false") + ",";
  json += "\"freeHeap\":" + String(ESP.getFreeHeap()) + ",";
  json += "\"freePsram\":" + String(ESP.getFreePsram()) + ",";
  json += "\"taskStackFree\":" + String(uxTaskGetStackHighWaterMark(NULL));   // bytes never used by this task's stack
  json += "}";
  server.send(200, "application/json", json);
}

// Home tab: the Running page data. Read-only. Never reads g_machine directly (it lives on core 1),
// only the snapshot copy.
static void handle_running()
{
  machine_web_t m;
  machine_web_snapshot(&m);
  String json = "{";
  json += "\"valid\":" + String(m.valid ? "true" : "false") + ",";
  json += "\"link\":" + String(m.link_ok ? "true" : "false") + ",";
  json += "\"usb\":" + String(m.usb ? "true" : "false") + ",";
  json += "\"running\":" + String(m.running ? "true" : "false") + ",";
  json += "\"busy\":" + String(m.busy) + ",";
  json += "\"test_mode\":" + String(m.test_mode) + ",";
  json += "\"runmode\":" + String(m.runmode) + ",";
  json += "\"sensors\":" + String(m.sensors) + ",";
  json += "\"router_rssi\":" + String(wifi_portal_rssi()) + ",";
  json += "\"mainboard_rssi\":" + String(m.mainboard_rssi) + ",";
  json += "\"poll_ms\":" + String(m.poll_ms) + ",";
  json += "\"nr\":" + String(m.nr) + ",\"nc\":" + String(m.nc) + ",";
  json += "\"folder\":\"" + json_escape(m.folder) + "\",";
  json += "\"col\":[";
  for (int c = 0; c < 2; c++) {
    if (c) json += ",";
    json += "{\"file\":\"" + json_escape(m.file[c]) + "\",\"pick\":" + String(m.pick[c]) +
            ",\"total\":" + String(m.height[c]) + ",\"repeat\":" + String(m.repeat[c]) + "}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");   // phones must not show an old copy
  server.send(200, "application/json", json);
}

static void handle_link()
{
  mb_link_status_t s;
  mbLinkStatusSnapshot(&s);
  machine_web_t m;
  machine_web_snapshot(&m);
  String json = "{";
  json += "\"mode\":" + String(mbLinkIsWifi() ? 1 : 0) + ",";
  json += "\"active\":\"" + String(mbLinkIsWifi() ? "Wi-Fi" : "RS485") + "\",";
  json += "\"linked\":" + String(m.link_ok ? "true" : "false") + ",";
  json += "\"main_board_joined\":" + String(WiFi.softAPgetStationNum() > 0 ? "true" : "false") + ",";
  json += "\"mainboard_rssi\":" + String(m.mainboard_rssi) + ",";
  json += "\"tx\":" + String(s.tx_count) + ",";
  json += "\"rx\":" + String(s.rx_count) + ",";
  json += "\"poll_ok\":" + String(s.poll_ok) + ",";
  json += "\"poll_fail\":" + String(s.poll_fail) + ",";
  json += "\"reconnects\":" + String(s.reconnects) + ",";
  json += "\"rtt_avg_ms\":" + String(s.rtt_avg_ms) + ",";
  json += "\"rtt_max_ms\":" + String(s.rtt_max_ms) + ",";
  json += "\"frames\":[";
  for (uint8_t i = 0; i < MB_LINK_FRAME_HISTORY; i++) {
    uint8_t index = (s.frame_count + MB_LINK_FRAME_HISTORY - 1 - i) % MB_LINK_FRAME_HISTORY;
    const mb_link_frame_t &f = s.frames[index];
    if (i) json += ",";
    String hex = "";
    for (uint8_t j = 0; j < f.len && j < MB_LINK_FRAME_BYTES; j++) {
      char b[4];
      snprintf(b, sizeof b, "%02X", f.data[j]);
      hex += b;
      if (j + 1 < f.len && j + 1 < MB_LINK_FRAME_BYTES) hex += " ";
    }
    json += "{\"dir\":\"" + String(f.dir ? f.dir : '?') + "\",\"hex\":\"" + json_escape(hex) + "\"}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

static bool parse_int_arg(const String &text, long min_value, long max_value, long *out)
{
  if (text.length() == 0) return false;
  char *end = nullptr;
  long value = strtol(text.c_str(), &end, 10);
  if (*end != '\0' || value < min_value || value > max_value) return false;
  *out = value;
  return true;
}

static uint32_t nextWebCommandId = 0;

static void handle_command()
{
  String name = server.arg("action");
  long value = 0, arg = 0;
  machine_web_action_t action;
  bool valid = false;

  if (name == "step") {
    valid = parse_int_arg(server.arg("direction"), -1, 1, &arg) && arg != 0;
    action = MACHINE_WEB_STEP;
  } else if (name == "pick" || name == "repeat" || name == "file") {
    valid = parse_int_arg(server.arg("col"), 0, 1, &arg) && parse_int_arg(server.arg("value"), 0, 2147483647L, &value);
    action = name == "pick" ? MACHINE_WEB_SET_PICK : name == "repeat" ? MACHINE_WEB_SET_REPEAT : MACHINE_WEB_SET_FILE;
  } else if (name == "runmode" || name == "folder" || name == "delete-folder" || name == "delete-file" || name == "test-start") {
    valid = parse_int_arg(server.arg("value"), 0, 2147483647L, &value);
    action = name == "runmode" ? MACHINE_WEB_SET_RUNMODE :
             name == "folder" ? MACHINE_WEB_SET_FOLDER :
             name == "delete-folder" ? MACHINE_WEB_DELETE_FOLDER :
             name == "delete-file" ? MACHINE_WEB_DELETE_FILE : MACHINE_WEB_TEST_START;
  } else if (name == "setting") {
    valid = parse_int_arg(server.arg("which"), MACHINE_SET_NR, MACHINE_SET_PROFILE, &arg) &&
            parse_int_arg(server.arg("value"), 0, 2147483647L, &value);
    action = MACHINE_WEB_SET_SETTING;
  } else if (name == "test-stop") {
    valid = true;
    action = MACHINE_WEB_TEST_STOP;
  } else {
    server.send(400, "application/json", "{\"error\":\"unknown action\"}");
    return;
  }

  if (!valid) {
    server.send(400, "application/json", "{\"error\":\"invalid arguments\"}");
    return;
  }

  if (++nextWebCommandId == 0) ++nextWebCommandId;
  if (!machine_web_submit(nextWebCommandId, action, (int)arg, (uint32_t)value)) {
    server.send(409, "application/json", "{\"error\":\"another command is still active\"}");
    return;
  }
  server.send(202, "application/json", "{\"id\":" + String(nextWebCommandId) + "}");
}

static void handle_command_status()
{
  long id;
  if (!parse_int_arg(server.arg("id"), 1, 2147483647L, &id)) {
    server.send(400, "application/json", "{\"error\":\"invalid command id\"}");
    return;
  }
  machine_web_status_t status;
  machine_web_get_status(&status);
  if (status.id != (uint32_t)id) {
    server.send(404, "application/json", "{\"error\":\"command not found\"}");
    return;
  }
  const char *state = status.state == MACHINE_WEB_QUEUED ? "queued" :
                      status.state == MACHINE_WEB_RUNNING ? "running" :
                      status.state == MACHINE_WEB_DONE ? "done" : "idle";
  String json = "{\"id\":" + String(status.id) + ",\"state\":\"" + state +
                "\",\"ok\":" + String(status.ok ? "true" : "false") + "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
  if (status.state == MACHINE_WEB_DONE) machine_web_ack(status.id);
}

// Menu data is requested on entering or refreshing a web menu, not on every live Running poll.
static void handle_menu()
{
  machine_menu_t m;
  machine_menu_snapshot(&m);
  String json = "{";
  json += "\"valid\":" + String(m.valid ? "true" : "false") + ",";
  json += "\"usb\":" + String(m.usb ? "true" : "false") + ",";
  json += "\"link\":" + String(m.link_ok ? "true" : "false") + ",";
  json += "\"test_mode\":" + String(m.test_mode) + ",";
  json += "\"runmode\":" + String(m.runmode) + ",";
  json += "\"test_mode\":" + String(m.test_mode) + ",";
  json += "\"foldernum\":" + String(m.foldernum) + ",";
  json += "\"nr\":" + String(m.nr) + ",\"nc\":" + String(m.nc) + ",";
  json += "\"invert\":" + String(m.invert) + ",\"profile\":" + String(m.profile) + ",";
  json += "\"selected_file\":[" + String(m.selected_file[0]) + "," + String(m.selected_file[1]) + "],";
  json += "\"folders\":[";
  for (int i = 0; i < m.totalfolder; i++) {
    if (i) json += ",";
    json += "\"" + json_escape(String(m.folders[i])) + "\"";
  }
  json += "],\"files\":[";
  for (int i = 0; i < m.totalfile; i++) {
    if (i) json += ",";
    json += "\"" + json_escape(String(m.files[i])) + "\"";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

static void handle_not_found()
{
  if (captiveOn) {                                // captive portal: send every unknown URL to the setup page
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/");
    server.send(302, "text/plain", "");
  } else {
    server.send(404, "text/plain", "Not found");
  }
}

// ---- OTA upload ----
static bool otaStarted = false;                   // Update.begin() done for this upload
static bool otaFailed = false;
static bool otaDone = false;
static String otaError;

static void ota_fail(const String &why)
{
  if (otaStarted) Update.abort();
  otaStarted = false;
  otaFailed = true;
  otaError = why;
  Serial.printf("[OTA] FAILED: %s\n", why.c_str());
}

// The first bytes of the file are the image header. Check them before erasing anything, so a wrong
// file (e.g. the main board's .bin, which is for a plain ESP32) is refused at once with a clear reason.
static bool ota_header_ok(const uint8_t *buf, size_t len)
{
  if (len < sizeof(esp_image_header_t) || buf[0] != ESP_IMAGE_HEADER_MAGIC) {
    ota_fail("not an ESP32 firmware file");
    return false;
  }
  const esp_image_header_t *h = (const esp_image_header_t *)buf;
  if (h->chip_id != CONFIG_IDF_FIRMWARE_CHIP_ID) {
    ota_fail("wrong board image (chip id " + String(h->chip_id) + ", this panel needs " + String(CONFIG_IDF_FIRMWARE_CHIP_ID) + ")");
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
      Serial.printf("[OTA] upload started: %s\n", up.filename.c_str());
      break;

    case UPLOAD_FILE_WRITE:
      if (otaFailed) return;                      // keep reading the rest of the upload, but ignore it
      if (!otaStarted) {
        if (!ota_header_ok(up.buf, up.currentSize)) return;
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) { ota_fail(Update.errorString()); return; }
        otaStarted = true;
      }
      if (Update.write(up.buf, up.currentSize) != up.currentSize) ota_fail(Update.errorString());
      break;

    case UPLOAD_FILE_END:
      if (otaFailed) return;
      if (!otaStarted) { ota_fail("empty file"); return; }
      if (Update.end(true)) {                     // true: size was unknown, take what was written; verifies the image
        otaDone = true;
        otaStarted = false;
        Serial.printf("[OTA] %u bytes written and verified\n", (unsigned)up.totalSize);
      } else {
        ota_fail(Update.errorString());
      }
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
    Serial.println("[OTA] restarting into the new firmware");
    delay(1000);
    ESP.restart();
  } else {
    server.send(500, "text/plain", otaError.length() ? otaError : String("no firmware received"));
  }
}

static char panelLogResponse[8192];

static void handle_panel_logs()
{
  size_t length = mbLogSnapshot(panelLogResponse, sizeof(panelLogResponse));
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(length);
  server.send(200, "text/plain; charset=utf-8", "");
  for (size_t offset = 0; offset < length; offset += 256) {
    size_t chunk = length - offset < 256 ? length - offset : 256;
    server.sendContent(panelLogResponse + offset, chunk);
  }
}

// ---- the task ----
static void portal_task(void *)
{
  refresh_firmware_info();
  Preferences p;
  p.begin("wifi", true);
  savedSsid = p.getString("ssid", "");
  savedPass = p.getString("pass", "");
  p.end();

  uint64_t mac = ESP.getEfuseMac();
  snprintf(apSsid, sizeof apSsid, "TilT-Loom-%02X%02X", (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));

  WiFi.persistent(false);                         // credentials live in our "wifi" namespace only
  WiFi.setHostname(WP_HOSTNAME);                  // the name the router shows in its DHCP list
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                           // avoid 100-300 ms random sleep latency on the router link
  WiFi.setAutoReconnect(false);                   // retry manually every 30-60 s to avoid channel churn / AP disruption
  WiFi.onEvent(on_sta_disconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

  ap_start();                                     // always, first: the main board joins it, router or not
  WiFi.setTxPower(WIFI_POWER_19_5dBm);            // highest Arduino setting; actual RF power depends on module limits
  if (savedSsid.length()) {
    Serial.printf("[WiFi] connecting to %s (DHCP)...\n", savedSsid.c_str());
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < WP_CONNECT_MS) vTaskDelay(pdMS_TO_TICKS(100));
    if (WiFi.status() != WL_CONNECTED) {
      Serial.printf("[WiFi] could not join %s (reason %u)\n", savedSsid.c_str(), lastDisconnectReason);
      captive_start();
    }
  } else {
    Serial.println("[WiFi] no saved network");
    captive_start();
  }

  if (MDNS.begin(WP_HOSTNAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, []() { server.send(200, "text/html", PORTAL_HTML); });
  server.on("/scan", HTTP_GET, handle_scan);
  server.on("/save", HTTP_POST, handle_save);
  server.on("/info", HTTP_GET, handle_info);
  server.on("/running", HTTP_GET, handle_running);
  server.on("/link", HTTP_GET, handle_link);
  server.on("/menu", HTTP_GET, handle_menu);
  server.on("/command", HTTP_POST, handle_command);
  server.on("/command", HTTP_GET, handle_command_status);
  server.on("/logs", HTTP_GET, handle_panel_logs);
  server.on("/update", HTTP_POST, handle_upload_done, handle_upload_chunk);
  server.onNotFound(handle_not_found);
  server.begin();

  bool wasConnected = false, confirmed = false;
  uint32_t lastRetry = millis(), lastCheck = 0;

  for (;;) {
    if (captiveOn) dns.processNextRequest();
    server.handleClient();

    uint32_t now = millis();
    if (now - lastCheck >= 1000) {                // connection bookkeeping once a second
      lastCheck = now;
      bool connected = WiFi.status() == WL_CONNECTED;
      if (connected && !wasConnected) {
        char build[sizeof(((wifi_portal_firmware_t *)0)->build)];
        running_firmware_build(build, sizeof build);
        Serial.printf("[WiFi] connected to %s, IP %s, http://%s.local\n",
                      WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WP_HOSTNAME);
        Serial.printf("[WiFi] firmware build %s, slot %s, signal %d dBm\n",
                      build,
                      esp_ota_get_running_partition()->label, WiFi.RSSI());
        Serial.println("[WiFi] AP stays on for the main board, setup redirect off");
        captive_stop();
      } else if (!connected && wasConnected) {
        Serial.println("[WiFi] connection lost, reconnecting...");
        captive_start();                          // router gone: phones on the AP get the setup page again
      }
      if (!connected) {
        if (savedSsid.length() && now - lastRetry >= WP_RETRY_MS) {
          lastRetry = now;
          Serial.printf("[WiFi] retry %s (last reason %u)\n", savedSsid.c_str(), lastDisconnectReason);
          WiFi.disconnect();                      // stop the driver's own reconnect first, else begin() is refused
          WiFi.begin(savedSsid.c_str(), savedPass.c_str());
        }
      }
      wasConnected = connected;
      wifiPortalRssi = connected ? WiFi.RSSI() : 0;
      wifiState = connected ? WIFI_STATE_CONNECTED : apOn ? WIFI_STATE_SETUP_AP : WIFI_STATE_OFF;

      if (!confirmed && now >= WP_CONFIRM_MS) { confirm_firmware(); confirmed = true; }
    }
    vTaskDelay(pdMS_TO_TICKS(2));                 // give the idle task on core 0 a turn (watchdog)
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

void wifi_portal_start(void)
{
  static bool started = false;
  if (started) return;
  started = true;
  // Core 0: loop() and LVGL run on core 1 (CONFIG_ARDUINO_RUNNING_CORE=1).
  xTaskCreatePinnedToCore(portal_task, "wifi_portal", WP_TASK_STACK, nullptr, 1, nullptr, 0);
}
