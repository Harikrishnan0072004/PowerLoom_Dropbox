#include "lcd_driver.h"
#include "platform_api.h"

#include <stdio.h>

#if DROPBOX_FEATURE_LCD
static uint8_t lcd_backlight = LCD_BIT_BL;

static void lcd_i2c_write(uint8_t data) {
  platform_i2c_begin_transmission(LCD_ADDR);
  platform_i2c_write(data);
  platform_i2c_end_transmission(true);
}

static void lcd_pulse_enable(uint8_t data) {
  lcd_i2c_write(data | LCD_BIT_EN);
  platform_delay_us(1);
  lcd_i2c_write(data & (uint8_t)~LCD_BIT_EN);
  platform_delay_us(50);
}

static void lcd_write4(uint8_t nibble, uint8_t mode) {
  lcd_pulse_enable((uint8_t)(((nibble & 0x0F) << 4) | mode | lcd_backlight));
}

static void lcd_send(uint8_t value, bool is_data) {
  uint8_t mode = is_data ? LCD_BIT_RS : 0x00;
  lcd_write4(value >> 4, mode);
  lcd_write4(value & 0x0F, mode);
}

static void lcd_command(uint8_t command) {
  lcd_send(command, false);
}

static void lcd_char(char character) {
  lcd_send((uint8_t)character, true);
}

static void lcd_clear(void) {
  lcd_command(0x01);
  platform_delay(2);
}

static void lcd_set_cursor(uint8_t col, uint8_t row) {
  static const uint8_t row_offsets[] = {0x00, 0x40, 0x14, 0x54};
  if (row >= LCD_ROWS) row = LCD_ROWS - 1;
  lcd_command((uint8_t)(0x80 | (col + row_offsets[row])));
}

void i2c_scan(void) {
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
    platform_log_line("[I2C]   NOTHING FOUND -- check SDA/SCL wiring and power");
  } else {
    platform_log("[I2C]   %d device(s). LCD_ADDR is set to 0x%02X\n",
                 found, LCD_ADDR);
  }
}

void lcd_backlight_set(bool on) {
  lcd_backlight = on ? LCD_BIT_BL : 0x00;
  lcd_i2c_write(lcd_backlight);
}

void lcd_init(void) {
  if (!board_i2c_init()) {
    platform_log_line("[I2C] Bus initialization failed");
  }

  platform_delay(50);
  lcd_write4(0x03, 0);
  platform_delay(5);
  lcd_write4(0x03, 0);
  platform_delay_us(150);
  lcd_write4(0x03, 0);
  platform_delay_us(150);
  lcd_write4(0x02, 0);

  lcd_command(0x28);
  lcd_command(0x0C);
  lcd_command(0x06);
  lcd_clear();
}

void lcd_print_line(uint8_t row, const char *text) {
  lcd_set_cursor(0, row);
  uint8_t i = 0;
  while (text[i] != '\0' && i < LCD_COLS) {
    lcd_char(text[i]);
    i++;
  }
  while (i < LCD_COLS) {
    lcd_char(' ');
    i++;
  }
}

void lcd_show_status(int pattern_index) {
  char line[LCD_COLS + 1];
  const int box = SHUTTLE_PATTERN[pattern_index];

  char box_str[LCD_COLS + 1];
  snprintf(box_str, sizeof(box_str), "BOX %d", box);
  snprintf(line, sizeof(line), "%-18.18sR*", box_str);
  lcd_print_line(0, line);

  snprintf(line, sizeof(line), "SET  %3d/%-3d",
           SHUTTLE_SET_POS[pattern_index], SHUTTLE_SET_LEN[pattern_index]);
  lcd_print_line(1, line);

  snprintf(line, sizeof(line), "PICK %3d/%-3d",
           pattern_index + 1, total_picks);
  lcd_print_line(2, line);

  const int remaining_in_block =
      SHUTTLE_SET_LEN[pattern_index] - SHUTTLE_SET_POS[pattern_index];
  const int next_index = wrap_pick(pattern_index + remaining_in_block + 1);
  snprintf(line, sizeof(line), "NEXT BOX %d : %d",
           SHUTTLE_PATTERN[next_index], SHUTTLE_SET_LEN[next_index]);
  lcd_print_line(3, line);
}

void lcd_show_jam(void) {
  char line[32];
  lcd_print_line(0, "**  SHUTTLE JAM  **");
  lcd_print_line(1, "MACHINE STOPPED");
  snprintf(line, sizeof(line), "Held at pick %d", current_pick_index + 1);
  lcd_print_line(2, line);
  lcd_print_line(3, "Clear SEN_1 input");
}
#endif
