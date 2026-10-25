#include "lcd_driver.h"

#if DROPBOX_FEATURE_LCD
namespace {
uint8_t lcd_backlight = LCD_BIT_BL;

/** Send one expander byte to the LCD backpack. */
void lcd_i2c_write(uint8_t data) {
  I2C_BUS.beginTransmission(LCD_ADDR);
  I2C_BUS.write(data);
  I2C_BUS.endTransmission();
}

/** Strobe the LCD enable bit with the required hold times. */
void lcd_pulse_enable(uint8_t data) {
  lcd_i2c_write(data | LCD_BIT_EN);
  delayMicroseconds(1);
  lcd_i2c_write(data & ~LCD_BIT_EN);
  delayMicroseconds(50);
}

/** Write one four-bit LCD nibble with its control and backlight bits. */
void lcd_write4(uint8_t nibble, uint8_t mode) {
  lcd_pulse_enable(((nibble & 0x0F) << 4) | mode | lcd_backlight);
}

/** Send a command or data byte to the LCD in four-bit mode. */
void lcd_send(uint8_t value, bool is_data) {
  uint8_t mode = is_data ? LCD_BIT_RS : 0x00;
  lcd_write4(value >> 4, mode);
  lcd_write4(value & 0x0F, mode);
}

/** Send an instruction byte to the LCD controller. */
void lcd_command(uint8_t cmd) {
  lcd_send(cmd, false);
}

/** Write one character to the LCD at the current cursor location. */
void lcd_char(char c) {
  lcd_send(static_cast<uint8_t>(c), true);
}

/** Clear the LCD display and wait for its longer command cycle. */
void lcd_clear() {
  lcd_command(0x01);
  delay(2);
}

/** Position the LCD cursor at the requested 20x4 character coordinate. */
void lcd_set_cursor(uint8_t col, uint8_t row) {
  static const uint8_t row_offsets[] = { 0x00, 0x40, 0x14, 0x54 };
  if (row >= LCD_ROWS) row = LCD_ROWS - 1;
  lcd_command(0x80 | (col + row_offsets[row]));
}
}

/** Scan the selected board's I2C bus and print responding addresses. */
void i2c_scan() {
  Serial.println("[I2C] scanning...");
  int found = 0;
  for (uint8_t address = 1; address < 127; address++) {
    I2C_BUS.beginTransmission(address);
    if (I2C_BUS.endTransmission() == 0) {
      Serial.printf("[I2C]   device at 0x%02X\n", address);
      found++;
    }
  }
  if (found == 0) {
    Serial.println("[I2C]   NOTHING FOUND -- check SDA/SCL wiring and power");
  } else {
    Serial.printf("[I2C]   %d device(s). LCD_ADDR is set to 0x%02X\n",
                  found, LCD_ADDR);
  }
}

/** Turn the LCD backpack backlight on or off. */
void lcd_backlight_set(bool on) {
  lcd_backlight = on ? LCD_BIT_BL : 0x00;
  lcd_i2c_write(lcd_backlight);
}

/** Initialize the selected board's I2C bus and wake the LCD controller. */
void lcd_init() {
  if (!board_i2c_init()) {
    Serial.println("[I2C] Bus initialization failed");
  }

  delay(50);
  lcd_write4(0x03, 0);
  delay(5);
  lcd_write4(0x03, 0);
  delayMicroseconds(150);
  lcd_write4(0x03, 0);
  delayMicroseconds(150);
  lcd_write4(0x02, 0);

  lcd_command(0x28);
  lcd_command(0x0C);
  lcd_command(0x06);
  lcd_clear();
}

/** Replace one LCD row with text padded to the full display width. */
void lcd_print_line(uint8_t row, const char *str) {
  lcd_set_cursor(0, row);
  uint8_t i = 0;
  while (str[i] != '\0' && i < LCD_COLS) {
    lcd_char(str[i]);
    i++;
  }
  while (i < LCD_COLS) {
    lcd_char(' ');
    i++;
  }
}

/** Render current pick, set, and next-box information on the LCD. */
void lcd_show_status(int pattern_index) {
  char line[LCD_COLS + 1];
  const int box = SHUTTLE_PATTERN[pattern_index];

  char box_str[LCD_COLS + 1];
  snprintf(box_str, sizeof(box_str), "BOX %d", box);
  snprintf(line, sizeof(line), "%-18sR*", box_str);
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

/** Render the stopped-machine jam screen on the LCD. */
void lcd_show_jam() {
  char line[LCD_COLS + 1];
  lcd_print_line(0, "**  SHUTTLE JAM  **");
  lcd_print_line(1, "MACHINE STOPPED");
  snprintf(line, sizeof(line), "Held at pick %d", current_pick_index + 1);
  lcd_print_line(2, line);
  lcd_print_line(3, "Clear SEN_1 input");
}
#endif
