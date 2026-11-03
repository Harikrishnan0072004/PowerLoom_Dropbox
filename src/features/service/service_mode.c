#include "../../../include/features/service/service_mode.h"
#include "../../../include/features/storage/eeprom_storage.h"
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
	lcd_print_line(3, "#=OK  B=DEL  *=BACK");
#endif
}

static void svc_draw_confirm(const char *question)
{
#if DROPBOX_LCD_16X2
	svc_center(0, question);
	lcd_print_line(1, "#=Yes  *=No");
#else
	lcd_print_line(0, "CONFIRM");
	lcd_print_line(1, "");
	svc_center(2, question);
	lcd_print_line(3, "#=Yes  *=No");
#endif
}

static void svc_draw_menu(void)
{
	const bool factory =
	    service_settings_design_source() == DESIGN_SOURCE_FACTORY;
#if DROPBOX_LCD_16X2
	lcd_print_line(0, "1 PIN  2 Design");
	lcd_print_line(1, factory ? "FACTORY *=Exit" : "USER    *=Exit");
#else
	lcd_print_line(0, "SERVICE MENU");
	lcd_print_line(1, "1 Change PIN");
	lcd_print_line(2, factory ? "2 Design: FACTORY" : "2 Design: USER");
	lcd_print_line(3, "* Exit");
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
		if (!svc_enter_pin("SERVICE MODE", "PIN: ", &pin))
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
	if (!service_settings_set_design_source(source)) {
		svc_notice(SVC_CROSS " SAVE FAILED");
		return;
	}

	if (source == DESIGN_SOURCE_FACTORY || !design_load_flash())
		design_load_default();
	if (!decompress_pattern()) {
		design_load_default();
		decompress_pattern();
	}
	current_pick_index = 0;
	picks_woven = 0;
	virtual_crank_angle = 0;
	pick_incremented_flag = true;
	mark_run_state_dirty();

	platform_log("[SERVICE] design source = %s\n",
		     source == DESIGN_SOURCE_FACTORY ? "FACTORY" : "USER");
	svc_notice(source == DESIGN_SOURCE_FACTORY ? SVC_TICK " FACTORY DESIGN"
						  : SVC_TICK " USER DESIGN");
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
