#include "../../../include/features/service/service_mode.h"
#include "../../../include/features/coils/coil_handling.h"
#include "../../../include/features/connectivity/wifi_portal.h"
#include "../../../include/features/service/design_source.h"
#include "../../../include/features/storage/service_settings.h"
#include "../../../include/features/display/lcd_driver.h"
#include "../../../include/platform_api.h"

#include <stdio.h>
#include <string.h>

#define SVC_CHORD_WINDOW_MS 1500
#define SVC_PIN_DIGITS 4
#define SVC_MAX_ATTEMPTS 3
#define SVC_NOTICE_MS 1500

/* CGRAM slot 1 holds the tick, slot 2 the cross (loaded by lcd_init). */
#define SVC_TICK "\x01"
#define SVC_CROSS "\x02"

bool service_chord_feed(char key)
{
	static uint32_t armed_at = 0;
	static bool armed = false;

	if (key == 0)
		return false;

	const bool fire = armed && key == 'R' &&
			  (uint32_t)(platform_millis() - armed_at) <=
			      SVC_CHORD_WINDOW_MS;
	armed = false;

	if (fire) {
		if (!loom_idle()) {
			platform_log_line(
			    "[SERVICE] chord ignored: loom is moving");
			return false;
		}
		return true;
	}

	if (key == 'L') {
		armed = true;
		armed_at = platform_millis();
	}
	return false;
}

static void svc_center(uint8_t row, const char *text)
{
	const int len = (int)strlen(text);
	char line[LCD_COLS + 1];
	memset(line, ' ', LCD_COLS);
	line[LCD_COLS] = '\0';

	int pad = (LCD_COLS - len) / 2;
	if (pad < 0)
		pad = 0;
	const int copy = len <= LCD_COLS - pad ? len : LCD_COLS - pad;
	if (copy > 0)
		memcpy(line + pad, text, (size_t)copy);
	lcd_print_line(row, line);
}

static void svc_notice(const char *text)
{
	lcd_print_line(0, "");
	svc_center(1, text);
	lcd_print_line(2, "");
	lcd_print_line(3, "");
	platform_delay(SVC_NOTICE_MS);
}

static void svc_draw_pin(const char *title, const char *value)
{
#if DROPBOX_LCD_16X2
	lcd_print_line(0, title);
	svc_center(1, value);
#else
	lcd_print_line(0, title);
	lcd_print_line(1, "");
	svc_center(2, value);
	lcd_print_line(3, "B=DEL");
#endif
}

static void svc_draw_confirm(const char *question)
{
#if DROPBOX_LCD_16X2
	svc_center(0, question);
	lcd_print_line(1, "");
#else
	lcd_print_line(0, "");
	lcd_print_line(1, "");
	svc_center(2, question);
	lcd_print_line(3, "");
#endif
}

static const char *svc_source_label(char *buf, size_t cap)
{
	const uint8_t source = service_settings_design_source();
	if (source == DESIGN_SOURCE_FACTORY)
		return "FACTORY";
	if (source == DESIGN_SOURCE_USER)
		return "USER";
	snprintf(buf, cap, "SLOT %u",
		 (unsigned)(source - DESIGN_SOURCE_SLOT_FIRST + 1));
	return buf;
}

static void svc_draw_menu(void)
{
	char label[12];
	const char *source = svc_source_label(label, sizeof label);
#if DROPBOX_LCD_16X2
	lcd_print_line(0, "1 PIN  2 Design");
	char line[20];
#if DROPBOX_FEATURE_OTA
	snprintf(line, sizeof line, "%-8s 3 OTA", source);
#else
	snprintf(line, sizeof line, "%s", source);
#endif
	lcd_print_line(1, line);
#else
	lcd_print_line(0, "1 Change PIN");
	char line[24];
	snprintf(line, sizeof line, "2 Design: %s", source);
	lcd_print_line(1, line);
#if DROPBOX_FEATURE_OTA
	lcd_print_line(2, "3 OTA update");
#else
	lcd_print_line(2, "3 (soon)");
#endif
	lcd_print_line(3, "");
#endif
}

/* Collect SVC_PIN_DIGITS key presses. Returns true on '#', false on '*'. */
static bool svc_enter_pin(const char *title, const char *prefix,
			  uint16_t *out)
{
	uint16_t value = 0;
	int digits = 0;
	char value_line[24];

	for (;;) {
		int pos = 0;
		if (prefix[0] != '\0')
			pos = snprintf(value_line, sizeof(value_line), "%s",
				       prefix);
		for (int i = 0; i < SVC_PIN_DIGITS && pos < 20; i++)
			value_line[pos++] = i < digits ? '*' : '_';
		value_line[pos] = '\0';

		svc_draw_pin(title, value_line);

		const char k = keypad_wait_key();
		if (k == '*')
			return false;
		if (k >= '0' && k <= '9' && digits < SVC_PIN_DIGITS) {
			value = (uint16_t)(value * 10 + (k - '0'));
			digits++;
		} else if (k == 'B' && digits > 0) {
			value /= 10;
			digits--;
		} else if (k == '#' && digits == SVC_PIN_DIGITS) {
			*out = value;
			return true;
		}
	}
}

static bool svc_authenticate(void)
{
	for (int attempt = 1; attempt <= SVC_MAX_ATTEMPTS; attempt++) {
		uint16_t pin = 0;
		if (!svc_enter_pin("", "PIN: ", &pin))
			return false;
		if (pin == service_settings_pin())
			return true;

		platform_log("[SERVICE] wrong PIN (%d of %d)\n", attempt,
			     SVC_MAX_ATTEMPTS);
		if (attempt == SVC_MAX_ATTEMPTS) {
			svc_notice(SVC_CROSS " ACCESS DENIED");
		} else {
			svc_notice(SVC_CROSS " WRONG PIN");
		}
	}
	return false;
}

static void svc_change_pin(void)
{
	uint16_t first = 0;
	uint16_t second = 0;

	if (!svc_enter_pin("NEW PIN", "", &first))
		return;
	if (!svc_enter_pin("REPEAT PIN", "", &second))
		return;

	if (first != second) {
		svc_notice(SVC_CROSS " PIN MISMATCH");
		return;
	}
	if (!service_settings_set_pin(first)) {
		svc_notice(SVC_CROSS " SAVE FAILED");
		return;
	}
	platform_log_line("[SERVICE] PIN updated");
	svc_notice(SVC_TICK " PIN SAVED");
}

static void svc_switch_source(void)
{
	const bool to_factory =
	    service_settings_design_source() == DESIGN_SOURCE_USER;

	svc_draw_confirm(to_factory ? "USE FACTORY?" : "USE USER?");
	if (keypad_wait_key() != '#')
		return;

	const uint8_t source =
	    to_factory ? DESIGN_SOURCE_FACTORY : DESIGN_SOURCE_USER;
	if (!design_source_apply(source)) {
		svc_notice(SVC_CROSS " SWITCH FAILED");
		return;
	}

	svc_notice(source == DESIGN_SOURCE_FACTORY ? SVC_TICK " FACTORY DESIGN"
						  : SVC_TICK " USER DESIGN");
}

static void svc_ota_update(void)
{
#if DROPBOX_FEATURE_OTA
	lcd_show_ota_screen(LCD_OTA_CONFIRM);
	if (keypad_wait_key() != 'A')
		return;

	coil_release_active();
	platform_log_line("[OTA] starting portal from service mode");
	lcd_show_ota_screen(LCD_OTA_PORTAL_STARTING);
	if (!wifi_portal_start()) {
		platform_log_line(
		    "[Wi-Fi] Could not start the setup portal task");
		lcd_show_ota_screen(LCD_OTA_PORTAL_FAILED);
		keypad_wait_key();
		return;
	}
	platform_delay(3000);
	lcd_show_ota_screen(LCD_OTA_PORTAL_STARTED);
	keypad_wait_key();
#else
	svc_notice("Coming soon");
#endif
}

static void svc_menu(void)
{
	for (;;) {
		svc_draw_menu();

		const char k = keypad_wait_key();
		if (k == '*') {
			platform_log_line("[SERVICE] menu closed");
			return;
		}
		if (k == '1') {
			svc_change_pin();
		} else if (k == '2') {
			svc_switch_source();
		} else if (k == '3') {
			svc_ota_update();
		}
	}
}

void service_mode(void)
{
	platform_log_line("[SERVICE] chord accepted");
	if (!svc_authenticate()) {
		platform_log_line("[SERVICE] access denied");
		return;
	}
	platform_log_line("[SERVICE] authenticated");
	svc_menu();
}
