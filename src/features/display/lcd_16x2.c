#include "../../../include/features/display/lcd_driver.h"
#include "../../../include/features/service/service_mode.h"
#include "../../../include/platform_api.h"

#include <stdio.h>
#include <string.h>

#if DROPBOX_FEATURE_LCD && DROPBOX_LCD_16X2

/* Parallel 4-bit HD44780 driver for the JHD 16x2A, following
 * reference/lcd_16x2.ino. Wiring comes from the LCD_PIN_* macros. */

static void lcd_pulse_enable(void)
{
	platform_digital_write(LCD_PIN_E, true);
	platform_delay_us(1);
	platform_digital_write(LCD_PIN_E, false);
	platform_delay_us(50);
}

static void lcd_write_nibble(uint8_t nibble, bool is_data)
{
	platform_digital_write(LCD_PIN_RS, is_data);
	platform_digital_write(LCD_PIN_D4, (nibble & 0x01) != 0);
	platform_digital_write(LCD_PIN_D5, (nibble & 0x02) != 0);
	platform_digital_write(LCD_PIN_D6, (nibble & 0x04) != 0);
	platform_digital_write(LCD_PIN_D7, (nibble & 0x08) != 0);
	lcd_pulse_enable();
}

static void lcd_send(uint8_t value, bool is_data)
{
	lcd_write_nibble(value >> 4, is_data);
	lcd_write_nibble(value & 0x0F, is_data);
}

static void lcd_command(uint8_t command)
{
	lcd_send(command, false);
}

static void lcd_char(char character)
{
	lcd_send((uint8_t)character, true);
}

static void lcd_set_cursor(uint8_t col, uint8_t row)
{
	static const uint8_t row_offsets[] = {0x00, 0x40};
	if (row >= LCD_ROWS)
		row = LCD_ROWS - 1;
	lcd_command((uint8_t)(0x80 | (col + row_offsets[row])));
}

/* 5x8 check-mark pattern; written to CGRAM slot 1 in lcd_init(). */
static const uint8_t lcd_glyph_tick[8] = {
    0x00, 0x01, 0x03, 0x16, 0x1C, 0x08, 0x00, 0x00};
/* 5x8 cross pattern; written to CGRAM slot 2 in lcd_init(). */
static const uint8_t lcd_glyph_cross[8] = {
    0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x00, 0x00};

void lcd_clear(void)
{
	lcd_command(0x01);
	platform_delay(2);
}

void lcd_init(void)
{
	/* The panel is parallel, but the I2C bus is still shared with the
	 * run-state storage and the boot scan. When that is off, the bus pins
	 * belong to the warp/weft sense inputs and must stay untouched. */
#if DROPBOX_FEATURE_RUNSTATE_STORAGE
	if (!board_i2c_init())
		platform_log_line("[I2C] init failed");
#endif

	platform_pin_output(LCD_PIN_RS);
	platform_pin_output(LCD_PIN_E);
	platform_pin_output(LCD_PIN_D4);
	platform_pin_output(LCD_PIN_D5);
	platform_pin_output(LCD_PIN_D6);
	platform_pin_output(LCD_PIN_D7);

	platform_delay(50);

	/* Datasheet 4-bit reset sequence: three 0x3 nibbles, then 0x2. */
	lcd_write_nibble(0x03, false);
	platform_delay(5);
	lcd_write_nibble(0x03, false);
	platform_delay_us(150);
	lcd_write_nibble(0x03, false);
	platform_delay_us(150);
	lcd_write_nibble(0x02, false);
	platform_delay_us(150);

	lcd_command(0x28);  // 4-bit, 2-line, 5x8 font
	lcd_command(0x0C);  // Display ON, cursor OFF
	lcd_command(0x06);  // Entry mode

	/* Check-mark glyph into CGRAM slot 1; '\x01' then renders a tick. */
	lcd_command(0x40 | (1u << 3));
	for (uint8_t i = 0; i < 8; i++)
		lcd_send(lcd_glyph_tick[i], true);

	/* Cross glyph into CGRAM slot 2; '\x02' then renders a cross. */
	lcd_command(0x40 | (2u << 3));
	for (uint8_t i = 0; i < 8; i++)
		lcd_send(lcd_glyph_cross[i], true);

	lcd_clear();
}

void lcd_backlight_set(bool on)
{
	(void)on;  /* Backlight is wired to the module's own A/K pins. */
}

void lcd_print_line(uint8_t row, const char *text)
{
	if (row >= LCD_ROWS || text == NULL)
		return;

	lcd_set_cursor(0, row);

	uint8_t i = 0;
	while (i < LCD_COLS && text[i] != '\0') {
		lcd_char(text[i]);
		i++;
	}
	while (i < LCD_COLS) {
		lcd_char(' ');
		i++;
	}
}

void i2c_scan(void)
{
	platform_log_line("[I2C] scanning...");
	int found = 0;
	for (uint8_t address = 1; address < 127; address++) {
		platform_i2c_begin_transmission(address);
		if (platform_i2c_end_transmission(true) == 0) {
			platform_log("[I2C]   device at 0x%02X\n", address);
			found++;
		}
	}
	if (found == 0)
		platform_log_line(
		    "[I2C]   NOTHING FOUND -- check SDA/SCL wiring and power");
	else
		platform_log("[I2C]   %d device(s) on the bus\n", found);
}

/* Compose one 16-column row: left text, right text, spaces between. */
static void compose_row(char *line, const char *left, const char *right)
{
	memset(line, ' ', LCD_COLS);
	line[LCD_COLS] = '\0';

	size_t l = strlen(left);
	if (l > LCD_COLS)
		l = LCD_COLS;
	memcpy(line, left, l);

	size_t r = strlen(right);
	if (r > LCD_COLS)
		r = LCD_COLS;
	memcpy(line + LCD_COLS - r, right, r);
}

void lcd_show_status(int pattern_index, bool running)
{
	if (pattern_index < 0 || pattern_index >= total_picks) {
		lcd_clear();
		lcd_print_line(0, "INVALID PICK");
		return;
	}

	char line[LCD_COLS + 1];
	char left[16];
	uint8_t box;
	uint16_t set_pos;
	uint16_t set_len;
	if (!design_pick_info(pattern_index, &box, &set_pos, &set_len)) {
		lcd_clear();
		lcd_print_line(0, "INVALID PICK");
		return;
	}

	snprintf(left, sizeof(left), "B:%d(%d/%d)",
		 box, set_pos, set_len);
	compose_row(line, left, running ? "R" : "S");
	lcd_print_line(0, line);

	const int remaining_in_block = set_len - set_pos;
	const int next_index =
	    wrap_pick(pattern_index + remaining_in_block + 1);
	uint8_t next_box;
	if (!design_pick_info(next_index, &next_box, NULL, NULL)) {
		lcd_clear();
		lcd_print_line(0, "INVALID PICK");
		return;
	}

	/* Counters print without padding; the next block's box number is
	 * pinned to the last column. */
	snprintf(line, sizeof(line), "T:(%d/%d)", pattern_index + 1,
		 total_picks);
	int used = (int)strlen(line);
	if (used > LCD_COLS - 1)
		used = LCD_COLS - 1;
	for (int i = used; i < LCD_COLS - 1; i++)
		line[i] = ' ';
	line[LCD_COLS - 1] = (char)('0' + next_box);
	line[LCD_COLS] = '\0';
	lcd_print_line(1, line);
}

void lcd_show_jam(void)
{
	lcd_print_line(0, "** SHUTTLE JAM**");
	lcd_print_line(1, "");
}

void lcd_show_firmware_updated(void)
{
	lcd_print_line(0, "FIRMWARE UPDATED");
	lcd_print_line(1, "Confirming 60s");
}

/* Compose one LCD_COLS-wide row with the text centred. */
static void lcd16_center_line(uint8_t row, const char *text)
{
	const int len = (int)strlen(text);
	int pad = (LCD_COLS - len) / 2;
	if (pad < 0)
		pad = 0;

	char line[LCD_COLS + 1];
	memset(line, ' ', LCD_COLS);
	line[LCD_COLS] = '\0';
	if (len > LCD_COLS - pad)
		memcpy(line + pad, text, (size_t)(LCD_COLS - pad));
	else
		memcpy(line + pad, text, (size_t)len);
	lcd_print_line(row, line);
}

void lcd_show_boot(void)
{
	char version_line[24];

	lcd16_center_line(LCD_ROW_BANNER, DROPBOX_BOOTUP_BANNER);
	snprintf(version_line, sizeof(version_line), "Dropbox %s",
		 DROPBOX_FIRMWARE_VERSION);
	lcd16_center_line(LCD_ROW_VERSION, version_line);
	platform_delay(2000);
}

void lcd_show_boot_status(const char *msg)
{
	lcd_clear();
	lcd_print_line(0, msg);
	platform_delay(2000);
}

void lcd_show_status_line(const char *msg)
{
	lcd_print_line(0, msg);
	platform_delay(2000);
}

void lcd_show_error(const char *msg)
{
	lcd_cursor_hide();
	lcd_print_line(LCD_ROW_ERROR, msg);
}

void lcd_show_design_loaded(int blocks, int picks)
{
	char line[LCD_COLS + 1];

	lcd_print_line(0, "DESIGN LOADED");
	snprintf(line, sizeof(line), "S%d  P%d", blocks, picks);
	lcd_print_line(1, line);
}

void lcd_show_design_cancelled(void)
{
	lcd_print_line(0, "CANCELLED");
	lcd_print_line(1, "Previous design kept");
}

void lcd_show_design_page(const PackedBlock *block1, int number1,
			  const PackedBlock *block2, int number2)
{
	char line[LCD_COLS + 1];

	if (block1 != NULL) {
		snprintf(line, sizeof(line), "S%d BOX%d X %3d", number1,
			 packed_block_box(block1),
			 (int)packed_block_picks(block1));
		lcd_print_line(0, line);
	} else {
		lcd_print_line(0, "");
	}

	if (block2 != NULL) {
		snprintf(line, sizeof(line), "S%d BOX%d X %3d", number2,
			 packed_block_box(block2),
			 (int)packed_block_picks(block2));
		lcd_print_line(1, line);
	} else {
		lcd_print_line(1, "");
	}

	lcd_print_line(2, "");
	lcd_print_line(3, "");
}

void lcd_show_design_error(const char *detail)
{
	lcd_print_line(0, "DESIGN ERROR");
	lcd_print_line(1, detail);
}

void lcd_show_ota_screen(LcdOtaScreen screen)
{
	switch (screen) {
	case LCD_OTA_CONFIRM:
		lcd_print_line(0, "Stop machine");
		lcd_print_line(1, "A=confirm");
		break;
	case LCD_OTA_PORTAL_STARTING:
		lcd_print_line(0, "Starting portal");
		lcd_print_line(1, "Keep machine stopped");
		break;
	case LCD_OTA_PORTAL_FAILED:
		lcd_print_line(0, "WI-FI PORTAL");
		lcd_print_line(1, "Could not start");
		break;
	case LCD_OTA_PORTAL_STARTED:
		lcd_print_line(0, "PORTAL STARTED");
		lcd_print_line(1, "AP: TilT-Loom-XXXX");
		break;
	}
}

void lcd_show_ota_result(bool confirmed)
{
	if (confirmed) {
		lcd_print_line(0, "OTA CONFIRMED");
		lcd_print_line(1, "Rollback cancelled");
	} else {
		lcd_print_line(0, "OTA CONFIRM FAILED");
		lcd_print_line(1, "Image still pending");
	}
}

void lcd_show_notice(bool saved)
{
	lcd16_center_line(0, "");
	lcd16_center_line(1, saved ? "\x01 DESIGN SAVED" : "DESIGN APPLIED");
}

void lcd_show_popup(const char *title, const char *detail)
{
	lcd16_center_line(0, title);
	lcd16_center_line(1, detail);
}

void lcd_cursor_show(uint8_t col, uint8_t row)
{
	lcd_set_cursor(col, row);
	lcd_command(0x0F);  // Display ON, cursor ON, blink ON
}

void lcd_cursor_hide(void)
{
	lcd_command(0x0C);  // Display ON, cursor OFF
}

static void lcd16_design_line(uint8_t row, const LcdDesignRow *r)
{
	char line[LCD_COLS + 1];

	if (r == NULL) {
		lcd_print_line(row, "");
		return;
	}

	const char box =
	    r->box >= 1 && r->box <= 4 ? (char)('0' + r->box) : '_';
	snprintf(line, sizeof(line), "S%d BOX%c[%.4s]", r->block, box,
		 r->picks);
	lcd_print_line(row, line);
}

void lcd_show_design_rows(const LcdDesignRow *above,
			  const LcdDesignRow *below, uint8_t cursor_line,
			  bool cursor_on_box, uint8_t cursor_index)
{
	lcd16_design_line(0, above);
	lcd16_design_line(1, below);

	const LcdDesignRow *cur = cursor_line ? below : above;
	if (cur == NULL)
		return;

	uint8_t digits = 1;
	for (int v = cur->block; v >= 10; v /= 10)
		digits++;

	if (cursor_on_box) {
		lcd_cursor_show((uint8_t)(5 + digits), cursor_line);
	} else {
		if (cursor_index > 3)
			cursor_index = 3;
		lcd_cursor_show((uint8_t)(7 + digits + cursor_index),
				cursor_line);
	}
}

#define LCD16_MENU_ITEMS 3

static const char *lcd_menu_label(int item)
{
	switch (item) {
	case 0:
		return "1 Design view";
	case 1:
		return "2 New design";
	default:
#if DROPBOX_FEATURE_OTA
		return "3 OTA update";
#else
		return "3 (soon)";
#endif
	}
}

static void lcd_draw_menu(int selected)
{
	if (selected < 0)
		selected = 0;
	if (selected >= LCD16_MENU_ITEMS)
		selected = LCD16_MENU_ITEMS - 1;

	/* Two-row window that scrolls to keep the highlight visible. */
	int top = selected;
	if (top > LCD16_MENU_ITEMS - LCD_ROWS)
		top = LCD16_MENU_ITEMS - LCD_ROWS;
	if (top < 0)
		top = 0;

	for (int row = 0; row < LCD_ROWS; row++) {
		const int item = top + row;
		char line[LCD_COLS + 1];
		if (item < LCD16_MENU_ITEMS)
			snprintf(line, sizeof(line), "%c%s",
				 item == selected ? '>' : ' ',
				 lcd_menu_label(item));
		else
			line[0] = '\0';
		lcd_print_line((uint8_t)row, line);
	}
}

int lcd_menu_select(void)
{
	/* Every entry starts on the first item. */
	int selected = 0;

	lcd_draw_menu(selected);

	while (true) {
		const char k = keypad_get_key();
		if (k == 0)
			continue;
		if (service_chord_feed(k))
			return LCD_MENU_SERVICE;
		if (k == '*')
			return -1;
		if (k == 'A') {
			selected = (selected + LCD16_MENU_ITEMS - 1) %
				   LCD16_MENU_ITEMS;
			lcd_draw_menu(selected);
		} else if (k == 'B') {
			selected = (selected + 1) % LCD16_MENU_ITEMS;
			lcd_draw_menu(selected);
		} else if (k == '#') {
			return selected;
		} else if (k >= '1' && k < (char)('1' + LCD16_MENU_ITEMS)) {
			return k - '1';
		}
	}
}

#endif /* DROPBOX_FEATURE_LCD && DROPBOX_LCD_16X2 */
