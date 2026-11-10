// Minimal ESP32-S3 OTA test: AP only, upload .bin from browser.
// Board: ESP32S3 Dev Module | PSRAM: Disabled | Flash 16MB
// Partition scheme MUST have two app slots (e.g. "16M Flash (3MB APP/9.9MB FATFS)" or default_16MB)
//
// Use: connect to WiFi "OTA-TEST" (pass 12345678), open http://192.168.4.1,
//      choose the sketch .bin (Sketch > Export Compiled Binary, the NON-bootloader one), Upload.

#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <esp_system.h>

#define FW_VERSION "2.0.0"   // change this in the 2nd build so you can see the update worked
#define LED_PIN    2         // change to a free GPIO with an LED, or ignore

WebServer server(80);
static bool otaOk = false;
static String otaErr;

static const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta name=viewport content="width=device-width,initial-scale=1">
<title>OTA test</title></head><body style="font-family:sans-serif;max-width:420px;margin:20px auto">
<h3>ESP32-S3 OTA test</h3>
<p>Version: %VER%<br>Build: %BUILD%<br>Slot: %SLOT%<br>Free heap: %HEAP%</p>
<form method=POST action=/update enctype=multipart/form-data>
<input type=file name=fw accept=.bin required><br><br>
<input type=submit value=Upload>
</form></body></html>
)HTML";

static String page()
{
	String s = FPSTR(PAGE);
	s.replace("%VER%", FW_VERSION);
	s.replace("%BUILD%", String(__DATE__) + " " + __TIME__);
	const esp_partition_t *p = esp_ota_get_running_partition();
	s.replace("%SLOT%", p ? p->label : "?");
	s.replace("%HEAP%", String(ESP.getFreeHeap()));
	return s;
}

static void handleUpload()
{
	HTTPUpload &up = server.upload();
	switch (up.status) {
	case UPLOAD_FILE_START:
		otaOk = false;
		otaErr = "";
		Serial.printf("[OTA] start: %s\n", up.filename.c_str());
		if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
			otaErr = Update.errorString();
			Serial.printf("[OTA] begin failed: %s\n", otaErr.c_str());
		}
		break;
	case UPLOAD_FILE_WRITE:
		if (otaErr.length())
			return;
		if (Update.write(up.buf, up.currentSize) != up.currentSize) {
			otaErr = Update.errorString();
			Serial.printf("[OTA] write failed: %s\n", otaErr.c_str());
		}
		break;
	case UPLOAD_FILE_END:
		if (otaErr.length())
			return;
		if (Update.end(true)) {
			otaOk = true;
			Serial.printf("[OTA] done: %u bytes\n", (unsigned)up.totalSize);
		} else {
			otaErr = Update.errorString();
			Serial.printf("[OTA] end failed: %s\n", otaErr.c_str());
		}
		break;
	case UPLOAD_FILE_ABORTED:
		Update.abort();
		otaErr = "aborted";
		Serial.println("[OTA] aborted");
		break;
	}
}

static void handleUploadDone()
{
	server.sendHeader("Connection", "close");
	if (otaOk) {
		server.send(200, "text/plain", "OK, restarting...");
		Serial.println("[OTA] restarting");
		Serial.flush();
		delay(1000);
		ESP.restart();
	} else {
		server.send(500, "text/plain", otaErr.length() ? otaErr : "failed");
	}
}

void setup()
{
	Serial.begin(115200);
	delay(1500);
	Serial.printf("\n[BOOT] reset reason: %d (1=POWERON 3=SW 4=PANIC 5/6/7=WDT 9=BROWNOUT)\n",
		      (int)esp_reset_reason());
	Serial.printf("[BOOT] version %s, build %s %s\n", FW_VERSION, __DATE__, __TIME__);

	const esp_partition_t *p = esp_ota_get_running_partition();
	Serial.printf("[BOOT] running slot: %s @0x%x\n", p ? p->label : "?", p ? p->address : 0);

	pinMode(LED_PIN, OUTPUT);

	WiFi.mode(WIFI_AP);
	WiFi.softAP("OTA-TEST", "12345678");
	// WiFi.setTxPower(WIFI_POWER_11dBm);  // uncomment if the board browns out
	Serial.printf("[WiFi] AP up: http://%s\n", WiFi.softAPIP().toString().c_str());

	server.on("/", HTTP_GET, []() { server.send(200, "text/html", page()); });
	server.on("/update", HTTP_POST, handleUploadDone, handleUpload);
	server.begin();

	// Confirm this image is good (cancels rollback to the old firmware).
	esp_ota_mark_app_valid_cancel_rollback();
}

void loop()
{
	server.handleClient();
	static uint32_t t = 0;
	if (millis() - t > 500) {
		t = millis();
		digitalWrite(LED_PIN, !digitalRead(LED_PIN));
	}
}
