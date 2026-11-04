#pragma once

#include "../../dropbox_state.h"
#include "lcd_layout.h"

#if DROPBOX_LCD_16X2
/** lcd_menu_select() result that asks the caller to open service mode. */
#define LCD_MENU_SERVICE (-2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FEATURE_LCD
/** Scan the selected board's I2C bus and print responding addresses. */
void i2c_scan(void);
/** Initialize the selected board's I2C bus and LCD backpack. */
void lcd_init(void);
/** Turn the LCD backpack backlight on or off. */
void lcd_backlight_set(bool on);
/** Replace one LCD row with text padded to the full display width. */
void lcd_print_line(uint8_t row, const char *str);
/** Render current pick, set, and next-box information on the LCD.
 *  running is true when picks are advancing; the top-right indicator
 *  shows R* while running and S* while the loom is stopped. */
void lcd_show_status(int pattern_index, bool running);
/** Render the stopped-machine jam screen on the LCD. */
void lcd_show_jam(void);
/** Render the first-boot-after-OTA notice on the LCD. */
void lcd_show_firmware_updated(void);
/** Position and enable the blinking hardware cursor. */
void lcd_cursor_show(uint8_t col, uint8_t row);
/** Disable the hardware cursor. */
void lcd_cursor_hide(void);
/** Render one design-entry stage. field holds four digit cells (' ' is
 *  empty); when asking_box is false the cursor marks field[cursor], or the
 *  box digit when box_focus is set. */
void lcd_show_design_entry(int block, int box, int total, bool asking_box,
			   const char field[4], uint8_t cursor, bool box_focus);
#if DROPBOX_LCD_16X2
/** Run the 2-line scrolling popup menu and return the chosen 0-based
 *  index, -1 for back, or LCD_MENU_SERVICE. */
int lcd_menu_select(void);
#endif

void lcd_clear(void);
#else
/** No-op LCD scanner used when LCD support is disabled. */
inline void i2c_scan(void) {}
/** No-op LCD initializer used when LCD support is disabled. */
inline void lcd_init(void) {}
/** Ignore backlight requests when LCD support is disabled. */
inline void lcd_backlight_set(bool) {}
/** Ignore LCD text when LCD support is disabled. */
inline void lcd_print_line(uint8_t, const char *) {}
/** Ignore status rendering when LCD support is disabled. */
inline void lcd_show_status(int, bool) {}
/** Ignore jam rendering when LCD support is disabled. */
inline void lcd_show_jam(void) {}
/** Ignore firmware-updated rendering when LCD support is disabled. */
inline void lcd_show_firmware_updated(void) {}
/** Ignore cursor requests when LCD support is disabled. */
inline void lcd_cursor_show(uint8_t, uint8_t) {}
/** Ignore cursor requests when LCD support is disabled. */
inline void lcd_cursor_hide(void) {}
/** Ignore design-entry rendering when LCD support is disabled. */
inline void lcd_show_design_entry(int, int, int, bool, const char *,
				  uint8_t, bool) {}
#if DROPBOX_LCD_16X2
/** Report "back" immediately when LCD support is disabled. */
inline int lcd_menu_select(void) { return -1; }
#endif
#endif

#ifdef __cplusplus
}
#endif
