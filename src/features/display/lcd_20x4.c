#include "../../../include/features/display/lcd_driver.h"
#include "../../../include/platform_api.h"

#include <stdio.h>
#include <string.h>

#if DROPBOX_FEATURE_LCD
#if !DROPBOX_LCD_16X2
static uint8_t lcd_backlight = LCD_BIT_BL;
static void lcd_i2c_write(uint8_t data)
{
    static uint8_t failures = 0;

    platform_i2c_begin_transmission(LCD_ADDR);
    platform_i2c_write(data);

    int result = platform_i2c_end_transmission(true);

#if DROPBOX_FEATURE_LCD_VERBOSE_LOG
    platform_log(
        "[LCD I2C] ADDR=0x%02X DATA=0x%02X STATUS=%d\n",
        LCD_ADDR,
        data,
        result
    );
#endif

    if (result == 0) {
        failures = 0;
        return;
    }

    failures++;
    platform_log(
        "[LCD ERROR] I2C transmission failed! DATA=0x%02X ERROR=%d\n",
        data,
        result
    );

    if (failures == 3) {
        const bool ok = platform_i2c_recover_ping(LCD_ADDR);
        platform_log("[LCD] bus recovery ping: %s\n",
                     ok ? "ACK (backpack alive)"
                        : "NO ACK (check power/wiring)");
    }
}

static void lcd_pulse_enable(uint8_t data)
{
	lcd_i2c_write(data | LCD_BIT_EN);
	platform_delay_us(1);
	lcd_i2c_write(data & (uint8_t)~LCD_BIT_EN);
	platform_delay_us(50);
}

static void lcd_write4(uint8_t nibble, uint8_t mode)
{
    uint8_t data =
        (uint8_t)(((nibble & 0x0F) << 4) |
                  mode |
                  lcd_backlight);

#if DROPBOX_FEATURE_LCD_VERBOSE_LOG
    platform_log(
        "[LCD NIBBLE] nibble=0x%X I2C_DATA=0x%02X RS=%d BL=%d\n",
        nibble & 0x0F,
        data,
        (mode & LCD_BIT_RS) ? 1 : 0,
        (lcd_backlight != 0) ? 1 : 0
    );
#endif

    lcd_pulse_enable(data);
}

static void lcd_send(uint8_t value, bool is_data)
{
    uint8_t mode = is_data ? LCD_BIT_RS : 0x00;

#if DROPBOX_FEATURE_LCD_VERBOSE_LOG
    if (is_data) {
        platform_log(
            "[LCD DATA] Char='%c' HEX=0x%02X\n",
            (value >= 32 && value <= 126) ? value : '.',
            value
        );
    } else {
        platform_log(
            "[LCD CMD] Command=0x%02X\n",
            value
        );
    }
#endif

    lcd_write4(value >> 4, mode);
    lcd_write4(value & 0x0F, mode);
}

static void lcd_command(uint8_t command)
{
	lcd_send(command, false);
}

static void lcd_char(char character)
{
	lcd_send((uint8_t)character, true);
}

 void lcd_clear(void)
{
	lcd_command(0x01);
	platform_delay(2);
}

static void lcd_set_cursor(uint8_t col, uint8_t row)
{
	static const uint8_t row_offsets[] = {0x00, 0x40, 0x14, 0x54};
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
	if (found == 0) {
		platform_log_line(
		    "[I2C]   NOTHING FOUND -- check SDA/SCL wiring and power");
	} else {
		platform_log(
		    "[I2C]   %d device(s). LCD_ADDR is set to 0x%02X\n", found,
		    LCD_ADDR);
	}
}

void lcd_backlight_set(bool on)
{
	lcd_backlight = on ? LCD_BIT_BL : 0x00;
	lcd_i2c_write(lcd_backlight);
}

void lcd_init(void)
{
    platform_log_line("[LCD] Initialization started");

    if (!board_i2c_init()) {
        platform_log_line("[LCD ERROR] I2C initialization failed");
    }

    platform_delay(50);

    platform_log_line("[LCD] Initializing 4-bit mode");

    lcd_write4(0x03, 0);
    platform_delay(5);

    lcd_write4(0x03, 0);
    platform_delay_us(150);

    lcd_write4(0x03, 0);
    platform_delay_us(150);

    lcd_write4(0x02, 0);

    platform_log_line("[LCD] Sending configuration commands");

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

    lcd_clear();        // Clear display

    platform_log_line("[LCD] Initialization completed");
}

void lcd_print_line(uint8_t row, const char *text)
{
    if (row >= LCD_ROWS || text == NULL) {
        return;
    }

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


void lcd_show_status(int pattern_index, bool running)
{
    // Check that the requested pick index is valid
    if (pattern_index < 0 || pattern_index >= total_picks) {
        lcd_clear();
        lcd_print_line(0, "INVALID PICK INDEX");
        return;
    }

    char line[LCD_COLS + 1];
    uint8_t box;
    uint16_t set_pos;
    uint16_t set_len;
    if (!design_pick_info(pattern_index, &box, &set_pos, &set_len)) {
        lcd_clear();
        lcd_print_line(0, "INVALID PICK INDEX");
        return;
    }

    char box_str[LCD_COLS + 1];
    snprintf(box_str, sizeof(box_str), "BOX %d", box);
    snprintf(line, sizeof(line), "%-18.18s%s", box_str,
             running ? "R*" : "S*");
    lcd_print_line(0, line);

    snprintf(line, sizeof(line), "SET  %3d/%-3d",
             set_pos, set_len);
    lcd_print_line(1, line);

    snprintf(line, sizeof(line), "PICK %3d/%-3d",
             pattern_index + 1, total_picks);
    lcd_print_line(2, line);

    const int remaining_in_block = set_len - set_pos;

    const int next_index =
        wrap_pick(pattern_index + remaining_in_block + 1);
    uint8_t next_box;
    uint16_t next_len;
    if (!design_pick_info(next_index, &next_box, NULL, &next_len)) {
        lcd_clear();
        lcd_print_line(0, "INVALID PICK INDEX");
        return;
    }

    snprintf(line, sizeof(line), "NEXT BOX %d : %d",
             next_box, next_len);
    lcd_print_line(3, line);
}


void lcd_show_jam(void)
{
	char line[32];
	lcd_print_line(0, "**  SHUTTLE JAM  **");
	lcd_print_line(1, "MACHINE STOPPED");
	snprintf(line, sizeof(line), "Held at pick %d", current_pick_index + 1);
	lcd_print_line(2, line);
	lcd_print_line(3, "Clear SEN_1 input");
}

void lcd_show_firmware_updated(void)
{
	lcd_print_line(0, "FIRMWARE UPDATED");
	lcd_print_line(1, "Update booted");
	lcd_print_line(2, "Confirming in 60s");
	lcd_print_line(3, "Do not power off");
}

/* Compose one LCD_COLS-wide row with the text centred. */
static void lcd20_center_line(uint8_t row, const char *text)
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

	lcd20_center_line(LCD_ROW_BANNER, DROPBOX_BOOTUP_BANNER);
	snprintf(version_line, sizeof(version_line), "Dropbox %s",
		 DROPBOX_FIRMWARE_VERSION);
	lcd20_center_line(LCD_ROW_VERSION, version_line);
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

void lcd_show_menu(bool ota_available)
{
	lcd_print_line(0, "1 Current design");
	lcd_print_line(1, "2 New design");
	lcd_print_line(2, ota_available ? "3 OTA update" : "3 (soon)");
	lcd_print_line(3, "");
}

void lcd_show_design_loaded(int blocks, int picks)
{
	char line[LCD_COLS + 1];

	lcd_print_line(0, "DESIGN LOADED");
	snprintf(line, sizeof(line), "S%d  P%d", blocks, picks);
	lcd_print_line(1, line);
	lcd_print_line(2, "");
	lcd_print_line(3, "");
}

void lcd_show_design_cancelled(void)
{
	lcd_print_line(0, "CANCELLED");
	lcd_print_line(1, "Previous design kept");
	lcd_print_line(2, "");
	lcd_print_line(3, "");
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
	lcd_print_line(2, "");
	lcd_print_line(3, "");
}

void lcd_show_ota_screen(LcdOtaScreen screen)
{
	switch (screen) {
	case LCD_OTA_CONFIRM:
		lcd_print_line(0, "Stop machine");
		lcd_print_line(1, "A=confirm");
		lcd_print_line(2, "");
		lcd_print_line(3, "");
		break;
	case LCD_OTA_PORTAL_STARTING:
		lcd_print_line(0, "Starting portal");
		lcd_print_line(1, "Keep machine stopped");
		lcd_print_line(2, "");
		lcd_print_line(3, "Please wait...");
		break;
	case LCD_OTA_PORTAL_FAILED:
		lcd_print_line(0, "WI-FI PORTAL");
		lcd_print_line(1, "Could not start");
		lcd_print_line(2, "");
		lcd_print_line(3, "");
		break;
	case LCD_OTA_PORTAL_STARTED:
		lcd_print_line(0, "PORTAL STARTED");
		lcd_print_line(1, "AP: TilT-Loom-XXXX");
		lcd_print_line(2, "http://tilt-loom.local");
		lcd_print_line(3, "");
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
	lcd20_center_line(0, "");
	lcd20_center_line(1, saved ? "\x01 DESIGN SAVED" : "DESIGN APPLIED");
	lcd20_center_line(2,
			  saved ? "Stored in flash" : "RAM only - no flash");
	lcd20_center_line(3, "");
}

void lcd_show_popup(const char *title, const char *detail)
{
	lcd20_center_line(0, "");
	lcd20_center_line(1, title);
	lcd20_center_line(2, detail);
	lcd20_center_line(3, "");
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

static void lcd20_design_line(uint8_t row, const LcdDesignRow *r)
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
	lcd20_design_line(0, above);
	lcd20_design_line(1, below);
	lcd_print_line(2, "");
	lcd_print_line(3, "");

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
#endif /* !DROPBOX_LCD_16X2 */
#endif
