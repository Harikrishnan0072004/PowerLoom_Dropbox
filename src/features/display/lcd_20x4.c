#include "../../../include/features/display/lcd_driver.h"
#include "../../../include/platform_api.h"

#include <stdio.h>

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
    const int box = shuttle_pattern[pattern_index];

    char box_str[LCD_COLS + 1];
    snprintf(box_str, sizeof(box_str), "BOX %d", box);
    snprintf(line, sizeof(line), "%-18.18s%s", box_str,
             running ? "R*" : "S*");
    lcd_print_line(0, line);

    snprintf(line, sizeof(line), "SET  %3d/%-3d",
             shuttle_set_pos[pattern_index],
             shuttle_set_len[pattern_index]);
    lcd_print_line(1, line);

    snprintf(line, sizeof(line), "PICK %3d/%-3d",
             pattern_index + 1, total_picks);
    lcd_print_line(2, line);

    const int remaining_in_block =
        shuttle_set_len[pattern_index] - shuttle_set_pos[pattern_index];

    const int next_index =
        wrap_pick(pattern_index + remaining_in_block + 1);

    snprintf(line, sizeof(line), "NEXT BOX %d : %d",
             shuttle_pattern[next_index], shuttle_set_len[next_index]);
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

void lcd_cursor_show(uint8_t col, uint8_t row)
{
	lcd_set_cursor(col, row);
	lcd_command(0x0F);  // Display ON, cursor ON, blink ON
}

void lcd_cursor_hide(void)
{
	lcd_command(0x0C);  // Display ON, cursor OFF
}

void lcd_show_design_entry(int block, int box, int total, bool asking_box,
			   const char field[4], uint8_t cursor, bool box_focus)
{
	char line[LCD_COLS + 1];

	snprintf(line, sizeof(line), "BLOCK %d of %d", block, MAX_BLOCKS);
	lcd_print_line(0, line);

	if (asking_box) {
		lcd_print_line(1, ">BOX ?  1-4");
		snprintf(line, sizeof(line), "TOTAL PICK %04d", total);
		lcd_print_line(2, line);
		lcd_print_line(3, "#=finish  *=cancel");
		lcd_cursor_hide();
		return;
	}

	snprintf(line, sizeof(line), "BOX %d  %s", box, box_label(box));
	lcd_print_line(1, line);
	snprintf(line, sizeof(line), "PICKS [%.4s]", field);
	lcd_print_line(2, line);
	lcd_print_line(3, "#=save  *=clear");

	if (box_focus)
		lcd_cursor_show(4, 1);
	else
		lcd_cursor_show((uint8_t)(7 + cursor), 2);
}
#endif /* !DROPBOX_LCD_16X2 */
#endif
